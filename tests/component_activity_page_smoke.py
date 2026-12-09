"""实际服务读取长原文的多事件活动页；只使用本机模拟提供方和临时档案。"""
import io
import json
from pathlib import Path
import sys
import time
import sqlite3
from contextlib import closing
from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture
from deep_course_integration_smoke import DeepFixture, locate_deep_lab
from browser_api_wait import wait_for_api


class PageFixture(DeepFixture):
    largest_request = 0
    protocol_errors = []

    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        type(self).largest_request = max(type(self).largest_request, len(raw))
        self.rfile = io.BytesIO(raw)
        try:
            return super().do_POST()
        except Exception as error:
            type(self).protocol_errors.append(repr(error))
            raise


def main(executable, output, baseline=False):
    output.mkdir(parents=True, exist_ok=False)
    PageFixture.include_labs = True
    PageFixture.cloze_lab = True
    PageFixture.cloze_activity_page_stress = True
    PageFixture.component_activity_read_limit = 50
    PageFixture.component_activity_cursor_probe = not baseline
    PageFixture.component_activity_probe_pages = {}
    PageFixture.read_latest_activity = False
    fixture.FixtureAI = PageFixture
    with fixture.start_session(executable) as (info, api, _), sync_playwright() as runner:
        def wait(task_id):
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline:
                task = api('/api/learning-agent?taskId=' + task_id)
                if task['status'] not in ('pending', 'running'):
                    assert task['status'] in ('ready', 'waiting_student'), task.get('error')
                    return task
                time.sleep(.08)
            raise TimeoutError(task_id)

        course = wait(api('/api/generate-plan', dict(goal='长原文活动分页协议验证',mode='deep',requestId='page-plan'))['id'])['course']['id']
        lesson = wait(api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='page-start'))['task']['id'])['lesson']['id']
        path = '/api/deep-course?lessonId=' + lesson
        before = api(path)
        browser = runner.chromium.launch(headless=True,channel='msedge')
        try:
            page = browser.new_page(viewport=dict(width=1280,height=1000))
            errors = []
            page.on('pageerror',lambda error:errors.append(str(error)))
            page.goto(info['base']+'/deep-course?lessonId='+lesson)
            page.wait_for_function("document.getElementById('deep-course-app').dataset.ready==='true'")
            lab = locate_deep_lab(page, 'cloze-lab')
            first = lab.get_by_role('combobox',name='第1空',exact=True)
            calls = len(PageFixture.calls)
            for index in range(120):
                first.select_option('a' if index%2==0 else 'b')
            assert len(PageFixture.calls)==calls
            saved = wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('cloze-lab',{}).get('trace',{}).get('totalChanges',0)>=120)
            assert saved['componentDrafts']['cloze-lab']['trace']['truncated'] is False
            with page.expect_response(lambda response:response.url.endswith('/api/learning-agent/events') and response.request.method=='POST') as submitted:
                lab.get_by_role('button',name='请老师讨论当前选择',exact=True).click()
            response = submitted.value
            assert response.status==202,response.text()
            wait(response.json()['id'])
            read = next(call for call in reversed(PageFixture.calls) if isinstance(call,dict) and call.get('traceRead',{}).get('componentId')=='cloze-lab')
            trace = read['traceRead']
            encoded = len(json.dumps(trace,ensure_ascii=False,separators=(',',':')).encode())
            assert trace['offset']==0 and trace['storedEvents']>=120 and trace['hasMore'] is True
            assert trace['events'][0]['seq']==1
            assert [event['seq'] for event in trace['events']]==list(range(1,len(trace['events'])+1))
            assert len(trace['events'][0]['observation']['sourceFragments'])==21
            assert sum(len(part.encode()) for part in trace['events'][0]['observation']['sourceFragments'])==16000
            assert trace['events'][-1]['observation']['correctness'] is None
            if baseline:
                assert len(trace['events'])==50
            else:
                assert encoded<=trace['pageByteLimit'] and trace['encodedBytes']==encoded
                assert trace['nextOffset']==len(trace['events']) and trace['pageTruncatedByBytes'] is True
                assert trace['oversizedEvent'] is False
                pages = read['tracePages']
                assert len(pages)==3
                assert pages[1]['offset']==trace['nextOffset']
                assert pages[2]['offset']==trace['storedEvents']-1 and pages[2]['hasMore'] is False
                # 对照实际提交记录，验证页内容完整且读取未改变持久化输入。
                with closing(sqlite3.connect(info['database'])) as db:
                    stored = json.loads(db.execute('SELECT payload FROM LearningInteraction WHERE id=?',(trace['interactionId'],)).fetchone()[0])['componentActivities']['cloze-lab']
                assert len(stored['events'])==trace['storedEvents']
                for item in pages:
                    size = len(json.dumps(item,ensure_ascii=False,separators=(',',':')).encode())
                    assert size==item['encodedBytes'] and size<=item['pageByteLimit']
                    assert item['events']==stored['events'][item['offset']:item['nextOffset']]
                assert pages[0]['nextOffset']==pages[1]['offset']
                (output/'pages.json').write_text(json.dumps(pages,ensure_ascii=False,indent=2),encoding='utf-8')
            assert api(path)['lesson']['evaluations']==before['lesson']['evaluations']
            assert not errors,errors
            assert not PageFixture.protocol_errors,PageFixture.protocol_errors
            (output/'first-page.json').write_text(json.dumps(trace,ensure_ascii=False,indent=2),encoding='utf-8')
            result=dict(passed=True,baseline=baseline,paidModelRequests=0,storedEvents=trace['storedEvents'],returnedEvents=len(trace['events']),
                resultEncodedBytes=encoded,largestMockProviderRequestBytes=PageFixture.largest_request,
                nextOffset=trace.get('nextOffset'),formalEvaluationsUnchanged=True,pageErrors=errors)
            if not baseline:
                result['actualToolOffsets']=[item['offset'] for item in pages]
                result['savedEventsUnchanged']=True
            (output/'report.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
            print(json.dumps(result,ensure_ascii=False))
        finally:
            browser.close()


if __name__=='__main__':
    main(sys.argv[1],Path(sys.argv[2]).resolve(),'--baseline' in sys.argv[3:])
