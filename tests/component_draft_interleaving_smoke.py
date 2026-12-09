"""实际课堂故障注入：保存已提交但回执延迟，旧读取随后触发重绘，仍保留新操作。"""
import json
from pathlib import Path
import sys
import time
from urllib.parse import urlencode
from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture
from deep_course_integration_smoke import DeepFixture, locate_deep_lab
from browser_api_wait import wait_for_api


def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs = True
    DeepFixture.map_lab = True
    fixture.FixtureAI = DeepFixture
    with fixture.start_session(executable) as (info, api, _), sync_playwright() as runner:
        def wait(task_id):
            deadline = time.monotonic() + 45
            while time.monotonic() < deadline:
                task = api('/api/learning-agent?taskId=' + task_id)
                if task['status'] not in ('running', 'pending'):
                    assert task['status'] in ('ready', 'waiting_student'), task
                    return task
                time.sleep(.05)
            raise TimeoutError(task_id)

        course = wait(api('/api/generate-plan', dict(goal='交错保存协议示例', mode='deep', requestId='draft-race-plan'))['id'])['course']['id']
        lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='draft-race-start'))['task']['id'])['lesson']['id']
        query = urlencode(dict(lessonId=lesson))
        path = '/api/deep-course?' + query
        browser = fixture.launch_test_browser(runner)
        page = browser.new_page(viewport=dict(width=1280, height=900))
        page.set_default_timeout(10000)
        errors, held_drafts, held_reads, packets = [], [], [], []
        page.on('pageerror', lambda error: errors.append(str(error)))
        page.goto(info['base'] + '/deep-course?' + query)
        page.wait_for_function("document.getElementById('deep-course-app').dataset.ready === 'true'")
        lab = locate_deep_lab(page, 'map-lab')
        before = api(path)
        hold = dict(draft=True, read=False)

        def save_route(route):
            packet = route.request.post_data_json
            response = route.fetch(timeout=12000)
            packets.append(dict(status=response.status, packet=packet))
            if hold['draft'] and packet['componentId'] == 'map-lab':
                hold['draft'] = False
                held_drafts.append((route, response))
            else:
                route.fulfill(response=response)

        def read_route(route):
            response = route.fetch(timeout=12000)
            if hold['read']:
                hold['read'] = False
                held_reads.append((route, response))
            else:
                route.fulfill(response=response)

        page.route('**/api/deep-course/component-draft', save_route)
        page.route('**/api/deep-course?*', read_route)
        lat = lambda: lab.get_by_role('spinbutton', name='探针纬度（−90至90°）', exact=True)
        lon = lambda: lab.get_by_role('spinbutton', name='探针经度（−180至180°）', exact=True)
        try:
            lon().fill('180')
            deadline = time.monotonic() + 10
            while not held_drafts and time.monotonic() < deadline:
                page.wait_for_timeout(25)
            assert held_drafts, '未捕获已提交但尚未交付的保存回执'
            assert api(path)['componentDrafts']['map-lab']['state']['probeLongitude'] == 180
            hold['read'] = True
            with page.expect_response(lambda r: r.url.endswith('/api/learning-agent/events') and r.request.method == 'POST') as accepted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            wait(accepted.value.json()['id'])
            deadline = time.monotonic() + 10
            while not held_reads and time.monotonic() < deadline:
                page.wait_for_timeout(25)
            assert held_reads, '未捕获课堂旧快照'
            lat().fill('90')
            page.evaluate("""()=>{window.forcedRedrawSeen=false;const title=document.getElementById('dc-title');
                window.redrawObserver=new MutationObserver(()=>{if(title.textContent.includes('受控重绘'))forcedRedrawSeen=true});
                redrawObserver.observe(title,{childList:true,subtree:true,characterData:true})}""")
            old_body = held_reads[0][1].json()
            old_body['lesson']['title'] += '（受控重绘）'
            held_reads[0][0].fulfill(response=held_reads[0][1], json=old_body)
            page.wait_for_function("window.forcedRedrawSeen")
            assert lat().input_value() == '90', '旧快照重绘覆盖了未确认的纬度操作'
            lon().fill('-123')
            lab.get_by_role('combobox', name='地点A', exact=True).select_option('b')
            lab.get_by_role('combobox', name='地点B', exact=True).select_option('a')
            held_drafts[0][0].fulfill(response=held_drafts[0][1])
            expected = dict(schemaVersion=1, contentVersion=1, selectedId='b', comparisonId='a', probeLatitude=90, probeLongitude=-123)
            saved = wait_for_api(page, api, path, lambda value: value.get('componentDrafts', {}).get('map-lab', {}).get('state') == expected)
            assert saved['lesson']['evaluations'] == before['lesson']['evaluations']
            assert not errors, errors
            report = dict(passed=True, paidModelRequests=0, mockAIOnly=True, delayedCommittedAck=True,
                staleReadRedraw=True, newerStateSaved=True, evaluationsUnchanged=True, packets=packets,
                pageErrors=errors, explainsOriginalTimeout=False)
            (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
            print(json.dumps({key: value for key, value in report.items() if key != 'packets'}, ensure_ascii=False))
        except Exception as error:
            diagnostic = dict(heldDrafts=len(held_drafts), heldReads=len(held_reads), packets=packets,
                actual=api(path).get('componentDrafts', {}), status=page.evaluate("document.getElementById('dc-status')?.textContent || ''"), pageErrors=errors, error=repr(error))
            (output / 'diagnostic.json').write_text(json.dumps(diagnostic, ensure_ascii=False, indent=2), encoding='utf-8')
            raise
        finally:
            for route, response in held_drafts + held_reads:
                try:
                    route.fulfill(response=response)
                except Exception:
                    pass
            browser.close()


if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve())
