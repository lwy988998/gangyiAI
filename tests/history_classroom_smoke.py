"""真实课堂HTTP验证课程时间轴、活动读取及隔离服务重启恢复；只使用模拟模型。"""
import copy
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys
import time
from urllib.error import HTTPError
from urllib.parse import urlencode
from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture
from deep_course_integration_smoke import DeepFixture

def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs = True; DeepFixture.history_course_events = True; fixture.FixtureAI = DeepFixture
    errors = []; restarted = None; restart_log = None
    with fixture.start_session(executable) as (info, api, process), sync_playwright() as runner:
        def wait(task):
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline:
                value = api('/api/learning-agent?taskId=' + task)
                if value['status'] not in ('pending', 'running'):
                    assert value['status'] in ('ready', 'waiting_student'), value.get('error')
                    return value
                time.sleep(.08)
            raise TimeoutError(task)
        try:
            course = wait(api('/api/generate-plan', dict(goal='课程事件排序协议验证', mode='deep', requestId='history-plan'))['id'])['course']['id']
            task = api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='history-start'))['task']['id']
            lesson = wait(task)['lesson']['id']; query = urlencode(dict(lessonId=lesson)); path = '/api/deep-course?' + query
            before = api(path); browser = fixture.launch_test_browser(runner)
            context = browser.new_context(viewport=dict(width=1280, height=900)); page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            ready = "document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base'] + '/deep-course?' + query); page.wait_for_function(ready)
            lab = page.locator('[data-media-id=history-lab]').first
            assert lab.locator('.il-history-list li').count() == 4
            assert '尚未自动核验' in lab.inner_text()
            calls = len(DeepFixture.calls)
            lab.get_by_role('button', name='协议夹具事件丙提前', exact=True).click()
            lab.get_by_role('button', name='协议夹具事件丙提前', exact=True).click()
            lab.get_by_role('button', name='协议夹具事件乙推后', exact=True).click()
            lab.get_by_role('button', name='协议夹具同日事件丁', exact=True).click()
            assert '符合日期先后' in lab.locator('.il-lab-result').inner_text()
            assert lab.get_by_role('link', name='查看当前事件来源').get_attribute('href') == 'https://example.org/d'
            assert len(DeepFixture.calls) == calls, '调整排序不能自动调用模型'
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as submitted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            response = submitted.value; assert response.status == 202, response.text()
            payload = response.request.post_data_json
            wait(response.json()['id'])
            call = next(item for item in reversed(DeepFixture.calls) if isinstance(item, dict) and item.get('event', {}).get('mediaState', {}).get('history-lab'))
            observed = call['event']['mediaState']['history-lab']
            expected_order = ['gamma', 'alpha', 'delta', 'beta']
            assert observed['order'] == expected_order and observed['chronological'] is True
            assert observed['sourceUrl'] == 'https://example.org/d' and observed['factVerification'] == 'course_provided_not_verified'
            assert observed['scoringEligible'] is False and observed['resultSource'] == 'program_calculation'
            trace = next(item['traceRead'] for item in reversed(DeepFixture.calls) if isinstance(item, dict) and item.get('traceRead', {}).get('componentId') == 'history-lab')
            assert trace['events'] and trace['events'][0]['observation']['factVerification'] == 'course_provided_not_verified'
            forged = copy.deepcopy(payload); forged['requestId'] = 'history-forged-source'
            forged['mediaState']['history-lab']['sourceUrl'] = 'https://example.org/forged'
            calls = len(DeepFixture.calls)
            try:
                api('/api/learning-agent/events', forged)
                raise AssertionError('服务端接受了学生替换来源')
            except HTTPError as error:
                assert error.code in (400, 409), error.code
            assert len(DeepFixture.calls) == calls
            page.wait_for_function("""async path=>{const data=await (await fetch(path)).json();return JSON.stringify(data.componentDrafts?.['history-lab']?.state?.order)===JSON.stringify(['gamma','alpha','delta','beta']);}""", arg=path)
            assert api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            # 提交后再作一次未提交操作，恢复必须来自草稿，不能用已提交活动掩盖丢失。
            lab.get_by_role('button', name='协议夹具事件甲', exact=True).click()
            page.wait_for_function("""async path=>{const data=await (await fetch(path)).json();return data.componentDrafts?.['history-lab']?.state?.selectedEvent==='alpha';}""", arg=path)
            browser_before = page.evaluate('async path=>(await fetch(path)).json()', path)
            (output / 'browser-before-restart.json').write_text(json.dumps(browser_before, ensure_ascii=False, indent=2), encoding='utf-8')
            (output / 'before-restart.json').write_text(json.dumps(api(path), ensure_ascii=False, indent=2), encoding='utf-8')
            context.close()
            # 只终止本测试创建的隔离服务，在同一虚构数据库上重新启动。
            process.terminate(); process.wait(timeout=20)
            env = dict(os.environ, DATABASE_PATH=info['database'], PORT=info['base'].rsplit(':', 1)[1], HOST='127.0.0.1',
                       AI_BASE_URL=info['fixture'] + '/v1', AI_API_KEY='fictional-fixture-key', AI_MODEL='fixture-v560', GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            restart_log = (output / 'restarted-service.log').open('wb')
            restarted = subprocess.Popen([str(Path(executable).resolve())], cwd=Path(__file__).resolve().parents[1], env=env,
                                         stdout=restart_log, stderr=restart_log, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
            deadline = time.monotonic() + 30
            while True:
                assert restarted.poll() is None, '隔离服务重启失败'
                try:
                    api('/health'); break
                except OSError:
                    if time.monotonic() >= deadline: raise
                    time.sleep(.1)
            context = browser.new_context(viewport=dict(width=390, height=900)); page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.add_init_script('window.initialStorageSize=localStorage.length')
            page.goto(info['base'] + '/deep-course?' + query); page.wait_for_function(ready)
            assert page.evaluate('window.initialStorageSize') == 0
            lab = page.locator('[data-media-id=history-lab]').first
            assert lab.locator('.il-history-list li').count() == 4
            restored = api(path)
            browser_after = page.evaluate('async path=>(await fetch(path)).json()', path)
            (output / 'browser-after-restart.json').write_text(json.dumps(browser_after, ensure_ascii=False, indent=2), encoding='utf-8')
            (output / 'after-restart.json').write_text(json.dumps(restored, ensure_ascii=False, indent=2), encoding='utf-8')
            assert lab.get_by_role('link', name='查看当前事件来源').get_attribute('href') == 'https://example.org/a'
            assert restored['componentDrafts']['history-lab']['state']['order'] == expected_order
            assert '符合日期先后' in lab.locator('.il-lab-result').inner_text()
            page.screenshot(path=output / 'history-restarted-390.png', full_page=True)
            assert api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            assert not errors, errors
            context.close(); browser.close()
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate(); restarted.wait(timeout=20)
            if restart_log: restart_log.close()
    report = dict(passed=True, mockAIOnly=True, paidModelRequests=0, courseConfigSaved=True, serverOrdering=True,
                  sourceReplacementRejected=True, traceToolRead=True, processRestartRestored=True,
                  newBrowserRestored=True, formalEvaluationsUnchanged=True, pageErrors=errors,
                  executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))

if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve())
