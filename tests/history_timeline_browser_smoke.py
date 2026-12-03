"""课程时间轴的真实浏览器操作检查；使用明示协议夹具，不代表史实或教学质量验收。"""
import functools
import copy
import json
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import sys
from playwright.sync_api import sync_playwright

def main(output):
    repo = Path(__file__).resolve().parents[1]
    output.mkdir(parents=True, exist_ok=True)
    fixture = json.loads((repo / 'tests/fixtures/interactive-labs-v1.json').read_text(encoding='utf-8'))
    case = next(item for item in fixture['cases'] if item['config'].get('datasetId') == 'course_events')
    years = copy.deepcopy(next(item for item in fixture['cases'] if item.get('expected', {}).get('chronology') == 'uncertain'))
    years['config']['events'].insert(0, dict(id='bce', label='协议夹具公元前事件', date='-0500', sourceUrl='https://example.org/bce'))
    years['state']['order'].insert(0, 'bce'); years['state']['selectedEvent'] = 'bce'
    class Handler(SimpleHTTPRequestHandler):
        def log_message(self, *_):
            pass
        def do_GET(self):
            if self.path == '/history-fixture':
                body = '''<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="stylesheet" href="/clarity.css"><link rel="stylesheet" href="/deep-course.css"><link rel="stylesheet" href="/interactive-labs-page.css">
<script src="/interactive-subjects.js"></script><body class="clarity-app labs-page"><main class="labs-main"><h1>课程事件排序 · 协议夹具</h1><div id="host"></div></main></body></html>'''.encode()
                self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.end_headers(); self.wfile.write(body)
            else:
                super().do_GET()
    server = ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Handler, directory=str(repo / 'public')))
    Thread(target=server.serve_forever, daemon=True).start()
    results = []
    try:
        with sync_playwright() as driver:
            browser = driver.chromium.launch(channel='msedge', headless=True)
            for width in (1280, 390):
                page = browser.new_page(viewport=dict(width=width, height=900))
                errors = []; page.on('pageerror', lambda error: errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/history-fixture')
                page.evaluate('''item=>{window.changes=[];window.lab=GangyiInteractiveSubjects.mount(document.querySelector('#host'),item.config,
                  {contentVersion:1,state:item.state,onChange:state=>changes.push(state)});}''', case)
                host = page.locator('#host')
                assert host.locator('.il-history-list li').count() == 4
                assert '尚未自动核验' in host.inner_text()
                host.get_by_role('button', name='协议夹具事件丙提前', exact=True).focus(); page.keyboard.press('Enter')
                assert '符合日期先后' in host.locator('.il-lab-result').inner_text()
                assert page.evaluate('document.activeElement.textContent') == '协议夹具事件丙'
                host.get_by_role('button', name='协议夹具事件甲', exact=True).click()
                assert host.get_by_role('link', name='查看当前事件来源').get_attribute('href') == 'https://example.org/a'
                saved = page.evaluate('lab.getState()')
                page.evaluate('''({config,state})=>{lab.destroy();window.lab=GangyiInteractiveSubjects.mount(document.querySelector('#host'),config,{contentVersion:1,state});}''', dict(config=case['config'], state=saved))
                assert page.evaluate('lab.getState()') == saved
                assert host.locator('.il-history-list li').count() == 4
                assert host.get_by_role('button', name='协议夹具同日事件丁推后', exact=True).is_disabled()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
                assert not errors, errors
                page.screenshot(path=output / f'history-{width}.png', full_page=True)
                page.evaluate('lab.destroy()'); assert host.locator('.il-subject').count() == 0
                page.evaluate('''item=>{window.lab=GangyiInteractiveSubjects.mount(document.querySelector('#host'),item.config,{contentVersion:1,state:item.state});}''', years)
                assert '公元前500年' in host.inner_text() and '2000年' in host.inner_text()
                assert '不能判定' in host.locator('.il-lab-result').inner_text()
                assert '符合日期先后' not in host.locator('.il-lab-result').inner_text()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
                page.screenshot(path=output / f'history-years-{width}.png', full_page=True)
                page.evaluate('lab.destroy()')
                results.append(dict(width=width, eventCount=4, ordering=True, sourceSwitch=True, stateRemount=True, bceYear=True, uncertainOrder=True, noOverflow=True, pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown(); server.server_close()
    report = dict(protocolFixtureOnly=True, realHistoryFactsEvaluated=False, paidModelRequests=0, views=results)
    (output / 'browser-results.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))

if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
