"""真实服务验证循环观察进入模型上下文、活动工具及同库草稿恢复；不作真实生物教学评价。"""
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
from browser_api_wait import wait_for_api


def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs = True
    DeepFixture.circulation_lab = True
    DeepFixture.read_latest_activity = True
    fixture.FixtureAI = DeepFixture
    errors, restarted, log = [], None, None
    with fixture.start_session(executable) as (info, api, process), sync_playwright() as runner:
        def wait(task):
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline:
                value = api('/api/learning-agent?taskId=' + task)
                if value['status'] not in ('pending', 'running'):
                    assert value['status'] in ('ready', 'waiting_student'), value.get('error')
                    return value
                time.sleep(.08)
            raise TimeoutError(task)

        try:
            course = wait(api('/api/generate-plan', dict(goal='人体双循环协议验证', mode='deep', requestId='circulation-plan'))['id'])['course']['id']
            lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='circulation-start'))['task']['id'])['lesson']['id']
            query = urlencode(dict(lessonId=lesson))
            path = '/api/deep-course?' + query
            before = api(path)
            browser = fixture.launch_test_browser(runner)
            context = browser.new_context(viewport=dict(width=1280, height=950))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.goto(info['base'] + '/deep-course?' + query)
            ready = "document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.wait_for_function(ready)
            lab = page.locator('[data-media-id=circulation-lab]').first
            calls = len(DeepFixture.calls)
            for _ in range(6):
                lab.get_by_role('button', name='下一步', exact=True).click()
            lab.get_by_role('combobox', name='比较血管A', exact=True).select_option('pulmonary_vein')
            lab.get_by_role('combobox', name='比较血管B', exact=True).select_option('systemic_artery')
            assert '左心室' in lab.locator('.il-lab-result').inner_text()
            assert len(DeepFixture.calls) == calls, '循环步进和血管选择不能逐次调用模型'
            with page.expect_response(lambda r: r.url.endswith('/api/learning-agent/events') and r.request.method == 'POST') as submitted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            response = submitted.value
            assert response.status == 202, response.text()
            payload = response.request.post_data_json
            wait(response.json()['id'])
            call = next(x for x in reversed(DeepFixture.calls) if isinstance(x, dict) and x.get('event', {}).get('mediaState', {}).get('circulation-lab'))
            observed = call['event']['mediaState']['circulation-lab']
            assert observed['step'] == 6 and observed['currentNode']['id'] == 'left_ventricle'
            assert observed['nextNode']['id'] == 'systemic_artery' and len(observed['walkedEdges']) == 6
            assert observed['selectedVessel']['id'] == 'pulmonary_vein' and observed['selectedVessel']['relativeOxygen'] == 'higher'
            assert observed['comparisonVessel']['kind'] == 'artery' and observed['sameRelativeOxygen'] is True
            assert observed['sameVesselKind'] is False and observed['sameFlowDirection'] is False
            assert observed['bloodOxygenPercent'] is None and observed['elapsedPhysiologicalSeconds'] is None
            assert observed['sourceUrls'][1].endswith('/20-1-structure-and-function-of-blood-vessels')
            assert observed['resultSource'] == 'program_lookup_and_path_replay' and observed['scoringEligible'] is False
            assert '正常成年人' in call['event']['text'] and '不是心动周期' in call['event']['text']
            trace = next(x['traceRead'] for x in reversed(DeepFixture.calls) if isinstance(x, dict) and x.get('traceRead', {}).get('componentId') == 'circulation-lab')
            assert trace['offset'] == trace['storedEvents'] - 1 and trace['hasMore'] is False
            assert trace['events'][0]['observation']['currentNode']['id'] == 'left_ventricle'
            (output / 'component-trace.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2), encoding='utf-8')
            forged = copy.deepcopy(payload)
            forged['requestId'] = 'circulation-forged-oxygen'
            forged['mediaState']['circulation-lab']['bloodOxygenPercent'] = 98
            calls = len(DeepFixture.calls)
            try:
                api('/api/learning-agent/events', forged)
                raise AssertionError('服务端接受了自报血氧结果')
            except HTTPError as error:
                assert error.code in (400, 409), error.code
            assert len(DeepFixture.calls) == calls
            # 提交后重新观察不同位置及血管，只从已确认的未提交草稿验证恢复。
            for _ in range(3):
                lab.get_by_role('button', name='上一步', exact=True).click()
            lab.get_by_role('combobox', name='比较血管A', exact=True).select_option('systemic_vein')
            lab.get_by_role('combobox', name='比较血管B', exact=True).select_option('pulmonary_artery')
            assert '肺毛细血管' in lab.locator('.il-lab-result').inner_text()
            expected = dict(schemaVersion=1, contentVersion=1, step=3, selectedVesselId='systemic_vein', comparisonVesselId='pulmonary_artery')

            def current(data):
                return data.get('componentDrafts', {}).get('circulation-lab', {}).get('state') == expected

            try:
                saved = wait_for_api(page, api, path, current)
            except TimeoutError:
                diagnostic = dict(expected=expected, actual=api(path).get('componentDrafts', {}), pageErrors=errors,
                    status=page.evaluate("document.getElementById('dc-status')?.textContent || ''"))
                (output / 'draft-diagnostic.json').write_text(json.dumps(diagnostic, ensure_ascii=False, indent=2), encoding='utf-8')
                raise
            assert saved['lesson']['evaluations'] == before['lesson']['evaluations']
            context.close()
            process.terminate()
            process.wait(timeout=20)
            env = dict(os.environ, DATABASE_PATH=info['database'], PORT=info['base'].rsplit(':', 1)[1], HOST='127.0.0.1',
                AI_BASE_URL=info['fixture'] + '/v1', AI_API_KEY='fictional-fixture-key', AI_MODEL='fixture-v560', GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            log = (output / 'restarted-service.log').open('wb')
            restarted = subprocess.Popen([str(Path(executable).resolve())], cwd=Path(info['runtimeDirectory']), env=env,
                stdout=log, stderr=log, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
            deadline = time.monotonic() + 30
            while True:
                assert restarted.poll() is None, '隔离服务重启失败'
                try:
                    api('/health')
                    break
                except OSError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(.1)
            context = browser.new_context(viewport=dict(width=390, height=950))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.add_init_script('window.initialStorageSize=localStorage.length')
            page.goto(info['base'] + '/deep-course?' + query)
            page.wait_for_function(ready)
            assert page.evaluate('window.initialStorageSize') == 0
            lab = page.locator('[data-media-id=circulation-lab]').first
            assert '肺毛细血管' in lab.locator('.il-lab-result').inner_text() and '由较低转为较高' in lab.locator('.il-lab-result').inner_text()
            assert lab.get_by_role('combobox', name='比较血管A', exact=True).input_value() == 'systemic_vein'
            assert lab.get_by_role('combobox', name='比较血管B', exact=True).input_value() == 'pulmonary_artery'
            assert lab.locator('tbody tr').nth(3).inner_text().count('含氧相对较低') == 2
            assert current(api(path)) and api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            lab.screenshot(path=output / 'circulation-restarted-390.png')
            assert not errors, errors
            context.close()
            browser.close()
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate()
                restarted.wait(timeout=20)
            if log:
                log.close()
    report = dict(passed=True, mockAIOnly=True, paidModelRequests=0, serverLookedUpAndReplayed=True,
        vesselKindAndOxygenSeparatedInContext=True, traceLatestPageRead=True, forgedOxygenRejected=True,
        unsubmittedStateRestoredAfterRestart=True, newBrowserRestored=True, formalEvaluationsUnchanged=True,
        pageErrors=errors, executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve())
