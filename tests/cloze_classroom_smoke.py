"""实际课堂回传、完整活动读取及同库重启恢复；模拟模型不冒充英语教学评价。"""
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


def main(executable, output, multiple_choice=False):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs = True
    DeepFixture.cloze_lab = True
    DeepFixture.cloze_choice_lab = multiple_choice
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

        def submitted_context():
            return next(call for call in reversed(DeepFixture.calls) if isinstance(call, dict) and
                        call.get('event', {}).get('mediaState', {}).get('cloze-lab'))

        def read_trace():
            return next(call['traceRead'] for call in reversed(DeepFixture.calls) if isinstance(call, dict) and
                        call.get('traceRead', {}).get('componentId') == 'cloze-lab')

        try:
            course = wait(api('/api/generate-plan', dict(goal='英语语境选词协议验证', mode='deep', requestId='cloze-plan'))['id'])['course']['id']
            lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1,
                requestId='cloze-start'))['task']['id'])['lesson']['id']
            path = '/api/deep-course?lessonId=' + lesson
            before = api(path)
            browser = runner.chromium.launch(headless=True, channel='msedge')
            context = browser.new_context(viewport=dict(width=1280, height=1000))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            query = urlencode(dict(lessonId=lesson))
            ready = "document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base'] + '/deep-course?' + query)
            page.wait_for_function(ready)
            lab = page.locator('[data-media-id=cloze-lab]').first
            first = lab.get_by_role('combobox', name='第1空', exact=True)
            second = lab.get_by_role('combobox', name='第2空', exact=True)
            focus = lab.get_by_role('combobox', name='说明哪个空', exact=True)
            discuss = lab.get_by_role('button', name='请老师讨论当前选择', exact=True)
            calls = len(DeepFixture.calls)
            first.focus()
            first.select_option('a')
            lab.get_by_role('textbox', name='解释第1空的选择（可不填）').fill('后文描述打开书的原因。')
            second.focus()
            lab.get_by_role('textbox', name='解释第2空的选择（可不填）').fill('我还在比较转折与补充，暂未选择。')
            assert len(DeepFixture.calls) == calls, '选词与解释理由不能逐次调用模型'

            def submit_discussion():
                with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as submitted:
                    discuss.click()
                response = submitted.value
                assert response.status == 202, response.text()
                wait(response.json()['id'])
                return response.request.post_data_json

            payload = submit_discussion()
            call = submitted_context()
            observed = call['event']['mediaState']['cloze-lab']
            assert observed['mode'] == ('multiple_choice' if multiple_choice else 'word_bank')
            assert observed['choices'] == ['a', None] and observed['allFilled'] is False
            assert observed['gaps'][0]['selectedText'] == 'because' and observed['gaps'][1]['selectedText'] is None
            assert observed['reasons'] == ['后文描述打开书的原因。', '我还在比较转折与补充，暂未选择。']
            assert observed['passageWithChoices'] == 'Lena opened the book because she wanted to review, [未选择] the bus was noisy.'
            assert observed['sourceFragments'] == ['Lena opened the book ', ' she wanted to review, ', ' the bus was noisy.']
            assert observed['sourceLabel'] == '课堂上传片段（协议示例）' and observed['sourceUrl'] is None
            assert observed['dataKind'] == 'course_provided_text_not_verified' and observed['referenceUrl'] is None
            assert observed['correctness'] is None and observed['scoringEligible'] is False
            assert observed['reasonSource'] == 'student_explanation_unverified'
            assert '正确性仍为null' in call['event']['text'] and '没有音频' in call['event']['text']
            activity = next(item['componentActivities']['cloze-lab'] for item in call['currentInputs'] if item.get('componentActivities', {}).get('cloze-lab'))
            assert activity['observationProjection']['fullDetailsTool'] == 'read_component_activity'
            assert 'sourceFragments' not in activity['lastObserved']
            assert activity['lastObserved']['reasons'] == observed['reasons']
            assert activity['recentEvents'][-1]['state']['reasons'] == observed['reasons']
            trace = read_trace()
            assert trace['offset'] == trace['storedEvents'] - 1 and trace['hasMore'] is False
            assert trace['events'][0]['observation']['sourceFragments'] == observed['sourceFragments']
            if multiple_choice:
                assert trace['events'][0]['observation']['gapOptions'][1] == [{'id':'a','text':'although'},{'id':'c','text':'and'}]
                assert 'gapOptions' not in activity['lastObserved']
            else:
                assert trace['events'][0]['observation']['wordBank'] == [{'id':'a','text':'because'},{'id':'b','text':'although'}]
            assert trace['events'][0]['observation']['reasons'] == observed['reasons']
            (output / 'short-component-trace.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2), encoding='utf-8')
            calls = len(DeepFixture.calls)
            for key, value in [('fragments', ['伪造原文']), ('options', [{'id':'x','text':'伪造词库'}]), ('score', 100)]:
                forged = copy.deepcopy(payload)
                forged['requestId'] = 'cloze-forged-' + key
                forged['mediaState']['cloze-lab'][key] = value
                try:
                    api('/api/learning-agent/events', forged)
                    raise AssertionError('接受了学生覆盖的' + key)
                except HTTPError as error:
                    assert error.code in (400, 409), error.code
            assert len(DeepFixture.calls) == calls
            if multiple_choice:
                wrong_scope = copy.deepcopy(payload)
                wrong_scope['requestId'] = 'cloze-cross-gap-id'
                wrong_scope['mediaState']['cloze-lab']['choices'] = ['a', 'b']
                wrong_scope['componentActivities']['cloze-lab']['events'][-1]['state']['choices'] = ['a', 'b']
                try:
                    api('/api/learning-agent/events', wrong_scope)
                    raise AssertionError('接受了只属于另一空位的标识')
                except HTTPError as error:
                    detail = error.read().decode('utf-8')
                    (output / 'cross-gap-rejection.json').write_text(detail, encoding='utf-8')
                    assert error.code in (400, 409) and '当前空位' in detail, detail
                assert len(DeepFixture.calls) == calls

            # 连续编辑长理由，强制触发字节上限；必须保存完整当前状态而不是拒绝整个草稿。
            focus.focus()
            focus.select_option('0')
            long_first = '🌱' * 100
            lab.get_by_role('textbox', name='解释第1空的选择（可不填）').fill(long_first)
            focus.focus()
            focus.select_option('1')
            second.focus()
            second.select_option('a' if multiple_choice else 'b')
            reason = lab.get_by_role('textbox', name='解释第2空的选择（可不填）')
            for index in range(110):
                reason.fill('r' * 397 + f'{index:03d}')
            assert len(DeepFixture.calls) == calls
            long_second = 'r' * 397 + '109'

            def long_saved(data):
                draft = data.get('componentDrafts', {}).get('cloze-lab', {})
                return draft.get('state', {}).get('reasons') == [long_first, long_second] and draft.get('trace', {}).get('truncated') is True

            saved = wait_for_api(page, api, path, long_saved)
            draft = saved['componentDrafts']['cloze-lab']
            trace_bytes = len(json.dumps(draft['trace']['events'], ensure_ascii=False, separators=(',', ':')).encode())
            assert trace_bytes <= 64000 and draft['trace']['totalChanges'] > len(draft['trace']['events'])
            assert draft['trace']['events'][-1]['seq'] == draft['trace']['totalChanges']
            assert draft['trace']['events'][0]['seq'] > 1
            submit_discussion()
            long_call = submitted_context()
            assert long_call['event']['mediaState']['cloze-lab']['allFilled'] is True
            assert long_call['event']['mediaState']['cloze-lab']['correctness'] is None
            assert long_call['event']['mediaState']['cloze-lab']['choices'] == ['a', 'a' if multiple_choice else 'b']
            assert [gap['selectedText'] for gap in long_call['event']['mediaState']['cloze-lab']['gaps']] == ['because', 'although']
            long_activity = next(item['componentActivities']['cloze-lab'] for item in long_call['currentInputs'] if item.get('componentActivities', {}).get('cloze-lab'))
            assert long_activity['truncated'] is True and long_activity['lastObserved']['reasons'] == [long_first, long_second]
            recent_summary_bytes = len(json.dumps(long_activity['recentEvents'], ensure_ascii=False, separators=(',', ':')).encode())
            assert recent_summary_bytes <= 32000
            long_trace = read_trace()
            assert long_trace['events'][0]['observation']['reasons'] == [long_first, long_second]
            assert long_trace['events'][0]['observation']['sourceFragments'] == observed['sourceFragments']
            (output / 'long-component-trace.json').write_text(json.dumps(long_trace, ensure_ascii=False, indent=2), encoding='utf-8')

            # 保存与已提交答案不同的未提交草稿，再关闭服务和全部浏览器上下文。
            first.focus()
            first.select_option('')
            second.focus()
            second.select_option('a')
            focus.focus()
            focus.select_option('0')
            unsubmitted_reason = '重启后仍保留的未提交解释 🌱'
            lab.get_by_role('textbox', name='解释第1空的选择（可不填）').fill(unsubmitted_reason)
            focus.focus()
            focus.select_option('1')
            lab.get_by_role('textbox', name='解释第2空的选择（可不填）').fill('')
            expected = dict(schemaVersion=1, contentVersion=1, choices=[None, 'a'], reasons=[unsubmitted_reason, ''], focusedGap=1)
            current = lambda data: data.get('componentDrafts', {}).get('cloze-lab', {}).get('state') == expected
            try:
                saved = wait_for_api(page, api, path, current)
            except TimeoutError:
                (output / 'draft-diagnostic.json').write_text(json.dumps(dict(expected=expected, actual=api(path).get('componentDrafts', {}),
                    status=page.evaluate("document.getElementById('dc-status')?.textContent || ''"), pageErrors=errors), ensure_ascii=False, indent=2), encoding='utf-8')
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
            lab = page.locator('[data-media-id=cloze-lab]').first
            assert lab.get_by_role('combobox', name='第1空', exact=True).input_value() == ''
            assert lab.get_by_role('combobox', name='第2空', exact=True).input_value() == 'a'
            assert lab.get_by_role('combobox', name='说明哪个空', exact=True).input_value() == '1'
            assert lab.get_by_role('textbox', name='解释第2空的选择（可不填）').input_value() == ''
            focus = lab.get_by_role('combobox', name='说明哪个空', exact=True)
            focus.focus()
            focus.select_option('0')
            assert lab.get_by_role('textbox', name='解释第1空的选择（可不填）').input_value() == unsubmitted_reason
            assert '已选择 1/2 空，尚未作正确性评价' in lab.locator('.il-lab-result').inner_text()
            assert api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            lab.screenshot(path=output / 'cloze-restarted-390.png')
            assert not errors, errors
            context.close()
            browser.close()
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate()
                restarted.wait(timeout=20)
            if log:
                log.close()
    report = dict(passed=True, mode='multiple_choice' if multiple_choice else 'word_bank', paidModelRequests=0, mockAIOnly=True, programBoundOriginalText=True,
        reasonsAndNullChoicesInContext=True, fullActivityToolRead=True, compactSummaryKeepsReasonLocations=True,
        forgedMaterialAndScoreRejected=True, longReasonTraceBytes=trace_bytes, longTraceTruncated=True,
        recentSummaryEncodedBytes=recent_summary_bytes, recentSummaryByteLimit=32000,
        unsubmittedDraftRestoredAfterSameDatabaseRestart=True, newBrowserInitialStorageEmpty=True,
        formalEvaluationsUnchanged=True, pageErrors=errors, executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve(), '--multiple-choice' in sys.argv[3:])
