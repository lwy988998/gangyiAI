"""实际服务的分片保存压力回归；使用临时档案和本机模拟提供方，不调用付费模型。"""
import io
import json
import math
from pathlib import Path
import sqlite3
import sys
import time
from urllib.error import HTTPError

from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture


class PressureFixture(fixture.FixtureAI):
    sent = []
    pieces = []

    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        request = json.loads(raw)
        marker = next((message['content'] for message in reversed(request.get('messages', []))
                       if message.get('role') == 'user' and
                       '流式展示保存压力回归：' in str(message.get('content', ''))), None)
        if marker is None:
            self.rfile = io.BytesIO(raw)
            return super().do_POST()
        gap = marker.endswith('upstream_gap')
        count = 150 if gap else 900
        type(self).pieces = [f'定位片段{i:04d}：' + '比较变化并说明观察到的关系。' * 3 + '\n' for i in range(count)]
        type(self).sent = []
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()
        for index, text in enumerate(self.pieces):
            if gap and index in (30, 75, 120):
                time.sleep(.75)
            chunk = {'choices': [{'delta': {'content': text}, 'finish_reason': None}]}
            self.wfile.write(('data: ' + json.dumps(chunk, ensure_ascii=False) + '\n\n').encode())
            self.wfile.flush()
            type(self).sent.append(time.time() * 1000)
            time.sleep(.01)
        self.wfile.write(b'data: [DONE]\n\n')
        self.wfile.flush()


def metrics(values):
    ordered = sorted(values)
    return {'count': len(values), 'p50Ms': ordered[len(ordered)//2],
            'p95Ms': ordered[min(len(ordered)-1, math.floor(len(ordered)*.95))], 'maxMs': max(ordered)}


def main():
    executable, output = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    output.mkdir(parents=True, exist_ok=False)
    fixture.FixtureAI = PressureFixture
    reports = []
    with fixture.start_session(executable) as (info, api, _), sync_playwright() as runner:
        browser = runner.chromium.launch(headless=True, channel='msedge')
        try:
            for mode in ('continuous', 'upstream_gap'):
                page = browser.new_page()
                errors = []
                page.on('pageerror', lambda error: errors.append(str(error)))
                page.goto(info['base'] + '/')
                if not page.evaluate('Boolean(window.GangyiAgent)'):
                    page.add_script_tag(url=info['base'] + '/learning-agent.js')
                page.evaluate('''()=>{
                  window.exposureWrites=[];window.activeExposure=0;window.maxActiveExposure=0;
                  const original=window.fetch;
                  window.fetch=async function(url,options){
                    if(String(url)!=='/api/learn/exposure')return original.call(this,url,options);
                    exposureWrites.push(JSON.parse(options.body));activeExposure++;
                    maxActiveExposure=Math.max(maxActiveExposure,activeExposure);
                    try{return await original.call(this,url,options)}finally{activeExposure--}
                  };
                }''')
                started = time.monotonic()
                value = api('/api/independent-chat/send', {'lessonId': info['lessonId'],
                    'text': '流式展示保存压力回归：' + mode, 'requestId': 'exposure-pressure-' + mode, 'webEnabled': False})
                task = value.get('task') or value['chat']['activeTask']
                page.evaluate('''id=>{
                  window.samples=[];window.pressureDone=false;
                  GangyiAgent.watch(id,{onEvent(event){
                    if(event.type==='delta')samples.push({seq:event.seq,at:Date.now(),text:event.text});return true;
                  },onState(task){if(!['pending','running'].includes(task.status))pressureDone=true}});
                }''', task['id'])
                page.wait_for_function('window.pressureDone', timeout=60000)
                page.evaluate('()=>GangyiAgent.flushExposure()')
                observed = page.evaluate('({samples,writes:exposureWrites,maxActive:maxActiveExposure})')
                samples, sent = observed['samples'], PressureFixture.sent
                assert len(samples) == len(sent) == len(PressureFixture.pieces), mode
                assert [sample['text'] for sample in samples] == PressureFixture.pieces, '分片丢失、重排或重复'
                delays = [max(0, sample['at'] - at) for sample, at in zip(samples, sent)]
                elapsed = time.monotonic() - started
                report = {'mode': mode, 'fragments': len(samples), 'characters': sum(map(len, PressureFixture.pieces)),
                          'providerToClient': metrics(delays), 'backgroundWrites': len(observed['writes']),
                          'maxConcurrentExposureRequests': observed['maxActive'], 'elapsedSeconds': elapsed}
                (output / (mode + '-observed.json')).write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
                # 门限容纳正常调度抖动，同时拒绝旧版随长回复累积数秒的排队。
                assert report['providerToClient']['p95Ms'] < 350, report
                assert report['providerToClient']['maxMs'] < 1000, report
                assert 1 <= len(observed['writes']) <= math.ceil(elapsed/.4) + 4, report
                assert observed['maxActive'] == 1, report
                connection = sqlite3.connect(Path(info['database']).as_uri() + '?mode=ro', uri=True)
                connection.execute('PRAGMA query_only=ON')
                saved = json.loads(connection.execute('SELECT value FROM ProfileMeta WHERE key=?',
                    ('agent-exposure:' + task['id'],)).fetchone()[0])
                connection.close()
                assert saved['seq'] >= samples[-1]['seq']
                assert set(saved['displayedSequences']) == {sample['seq'] for sample in samples}
                assert not saved['completeSequences'], '收到片段不能直接记为完整阅读'
                latest = api('/api/learning-agent?taskId=' + task['id'])
                non_message = next(event['seq'] for event in latest['events'] if event.get('type') != 'delta')
                invalid = [{'seq': latest['seq'] + 1, 'displayedSequences': []},
                           {'seq': latest['seq'], 'displayedSequences': [-1]},
                           {'seq': latest['seq'], 'displayedSequences': [non_message]},
                           {'seq': latest['seq'], 'displayedSequences': [], 'completeSequences': [non_message]}]
                for body in invalid:
                    try:
                        api('/api/learn/exposure', dict(body, taskId=task['id']))
                    except HTTPError as error:
                        assert error.code in (400, 409), error.code
                    else:
                        raise AssertionError('接受了未保存或非公开正文的展示序号')
                connection = sqlite3.connect(Path(info['database']).as_uri() + '?mode=ro', uri=True)
                after_rejection = json.loads(connection.execute('SELECT value FROM ProfileMeta WHERE key=?',
                    ('agent-exposure:' + task['id'],)).fetchone()[0])
                connection.close()
                assert after_rejection == saved, '拒绝的展示记录不得改变原已保存状态'
                report['invalidSequenceChecks'] = len(invalid)
                if mode == 'upstream_gap':
                    gaps = [samples[i]['at'] - samples[i-1]['at'] for i in (30, 75, 120)]
                    assert all(gap >= 500 for gap in gaps), '上游未发送内容时不能伪造连续文字'
                    report['upstreamGapVisibleMs'] = gaps
                assert not errors, errors
                report['allDisplayedSequencesPersisted'] = True
                reports.append(report)
                page.close()
        finally:
            browser.close()
    result = {'passed': True, 'paidModelRequests': 0,
              'scope': '实际产品服务与公共订阅客户端；未替换保存接口，不含真实提供方或完整课堂DOM绘制', 'reports': reports}
    (output / 'report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(result, ensure_ascii=False))


if __name__ == '__main__':
    main()
