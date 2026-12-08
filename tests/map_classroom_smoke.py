"""实际课堂提交、活动读取与同库重启验证；只用本机模拟模型和虚构地点。"""
import copy
from hashlib import sha256
import json
import math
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
from browser_request_trace import DraftRequestTrace, save_draft_diagnostic


def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs = True
    DeepFixture.map_lab = True
    DeepFixture.read_latest_activity = True
    fixture.FixtureAI = DeepFixture
    errors, restarted, log, draft_trace = [], None, None, None
    diagnostic_collectors = {'pageErrors': lambda: errors}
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
            course = wait(api('/api/generate-plan', dict(goal='课程地图协议示例（非实测）', mode='deep', requestId='map-plan'))['id'])['course']['id']
            lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='map-start'))['task']['id'])['lesson']['id']
            query = urlencode(dict(lessonId=lesson))
            path = '/api/deep-course?' + query
            before = api(path)
            browser = fixture.launch_test_browser(runner)
            context = browser.new_context(viewport=dict(width=1280, height=950))
            page = context.new_page()
            draft_trace = DraftRequestTrace(page)
            diagnostic_collectors.update(
                actual=lambda: api(path).get('componentDrafts', {}),
                status=lambda: page.evaluate("document.getElementById('dc-status')?.textContent || ''"))
            page.on('pageerror', lambda error: errors.append(str(error)))
            draft_responses = []
            def draft_response(response):
                if response.url.endswith('/api/deep-course/component-draft'):
                    draft_responses.append(dict(status=response.status, packet=response.request.post_data_json))
            page.on('response', draft_response)
            ready = "document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base'] + '/deep-course?' + query)
            page.wait_for_function(ready)
            lab = page.locator('[data-media-id=map-lab]').first
            lat = lambda: lab.get_by_role('spinbutton', name='探针纬度（−90至90°）', exact=True)
            lon = lambda: lab.get_by_role('spinbutton', name='探针经度（−180至180°）', exact=True)
            diagnostic_collectors.update(visibleLatitude=lambda: lat().input_value(timeout=1000),
                                         visibleLongitude=lambda: lon().input_value(timeout=1000))
            calls = len(DeepFixture.calls)
            draft_trace.mark('first-map-change')
            lon().fill('180')
            assert '222.38985' in lab.locator('.il-lab-result').inner_text()
            assert '材料时期A' in lab.inner_text()
            assert len(DeepFixture.calls) == calls, '每次改变经纬度不能调用模型'
            with page.expect_response(lambda r: r.url.endswith('/api/learning-agent/events') and r.request.method == 'POST') as submitted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            response = submitted.value
            assert response.status == 202, response.text()
            payload = response.request.post_data_json
            wait(response.json()['id'])
            call = next(x for x in reversed(DeepFixture.calls) if isinstance(x, dict) and x.get('event', {}).get('mediaState', {}).get('map-lab'))
            observed = call['event']['mediaState']['map-lab']
            assert abs(observed['comparisonDistanceKm'] - 6371 * math.pi / 90) < 1e-8
            assert abs(observed['probeToSelectedKm'] - 6371 * math.pi / 180) < 1e-8
            assert observed['longitudeSeparationDeg'] == 2 and observed['sphereRadiusKm'] == 6371
            assert observed['selectedPoint']['timeLabel'] == '材料时期A'
            assert observed['selectedPoint']['sourceUrl'] == 'https://example.org/course-a'
            assert observed['dataKind'] == 'course_provided_not_verified'
            assert observed['scoringEligible'] is False and observed['resultSource'] == 'program_calculation'
            assert '球极经度不唯一' in call['event']['text'] and '探索不评分' in call['event']['text']
            trace = next(x['traceRead'] for x in reversed(DeepFixture.calls) if isinstance(x, dict) and x.get('traceRead', {}).get('componentId') == 'map-lab')
            assert trace['offset'] == trace['storedEvents'] - 1 and trace['hasMore'] is False
            assert trace['events'][0]['observation']['longitudeSeparationDeg'] == 2
            (output / 'component-trace.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2), encoding='utf-8')
            forged = copy.deepcopy(payload)
            forged['requestId'] = 'map-forged-coordinates'
            forged['mediaState']['map-lab']['points'] = [{'id': 'a', 'latitude': 0, 'longitude': 0}]
            calls = len(DeepFixture.calls)
            try:
                api('/api/learning-agent/events', forged)
                raise AssertionError('学生替换课程固定坐标被接受')
            except HTTPError as error:
                assert error.code in (400, 409), error.code
            assert len(DeepFixture.calls) == calls
            # 提交后另存不同的未提交草稿，等待服务端确认后再关闭进程。
            draft_trace.mark('unsubmitted-map-change')
            lat().fill('90')
            lon().fill('-123')
            lab.get_by_role('combobox', name='地点A', exact=True).select_option('b')
            lab.get_by_role('combobox', name='地点B', exact=True).select_option('a')
            assert lat().input_value() == '90' and lon().input_value() == '-123', '课堂重绘覆盖了尚未同步的探针输入'
            assert lab.get_by_role('combobox', name='地点A', exact=True).input_value() == 'b'
            assert lab.get_by_role('combobox', name='地点B', exact=True).input_value() == 'a'
            expected = dict(schemaVersion=1, contentVersion=1, selectedId='b', comparisonId='a', probeLatitude=90, probeLongitude=-123)

            def current(data):
                return data.get('componentDrafts', {}).get('map-lab', {}).get('state') == expected

            diagnostic_collectors['expected'] = lambda: expected
            saved = wait_for_api(page, api, path, current)
            draft_trace.mark('server-state-confirmed')
            assert save_draft_diagnostic(output, draft_trace), '请求时间线写入失败'
            (output / 'draft-save-responses.json').write_text(json.dumps(draft_responses, ensure_ascii=False, indent=2), encoding='utf-8')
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
            lab = page.locator('[data-media-id=map-lab]').first
            assert lat().input_value() == '90' and lon().input_value() == '-123'
            assert lab.get_by_role('combobox', name='地点A', exact=True).input_value() == 'b'
            assert lab.get_by_role('combobox', name='地点B', exact=True).input_value() == 'a'
            assert '探针到A约 10,007.543' in lab.locator('.il-lab-result').inner_text()
            assert current(api(path)) and api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            lab.screenshot(path=output / 'map-restarted-390.png')
            assert not errors, errors
            context.close()
            browser.close()
        except Exception:
            if draft_trace is not None:
                save_draft_diagnostic(output, draft_trace, diagnostic_collectors)
            raise
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate()
                restarted.wait(timeout=20)
            if log:
                log.close()
    report = dict(passed=True, mockAIOnly=True, paidModelRequests=0, serverRecalculated=True,
        antimeridianDistanceInModelContext=True, fixedCoordinatesAndSourcesRetained=True, traceLatestPageRead=True,
        configurationForgeryRejected=True, unsubmittedStateRestoredAfterRestart=True, newBrowserRestored=True,
        formalEvaluationsUnchanged=True, pageErrors=errors, executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve())
