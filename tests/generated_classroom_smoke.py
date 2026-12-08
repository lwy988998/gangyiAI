"""生成互动的真实服务接入与浏览器验证；手写模拟模型，不作为真实AI能力证据。"""
import copy
from contextlib import closing
import hashlib
import io
import json
import os
from pathlib import Path
import socket
import sqlite3
import subprocess
import sys
import time
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import urlopen
from playwright.sync_api import expect, sync_playwright
import classroom_v560_fixture as fixture
from deep_course_integration_smoke import DeepFixture
from browser_api_wait import wait_for_api


class GeneratedFixture(DeepFixture):
    commands = {}
    receipts = {}
    read_latest_activity = True

    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        request = json.loads(raw)
        context = None
        results = []
        for message in request.get('messages', []):
            try:
                value = json.loads(message.get('content', ''))
                if isinstance(value, dict):
                    if 'event' in value:
                        context = value
                    results.extend(value.get('toolResults', []))
            except (ValueError, TypeError):
                pass
        key = context.get('event', {}).get('text') if context else None
        if key not in self.commands:
            self.rfile = io.BytesIO(raw)
            return super().do_POST()
        command = self.commands[key]
        completed = {item.get('id') for item in results}
        action = next((item for item in command if item['id'] not in completed), None)
        self.receipts[key] = results
        decision = dict(teaching=dict(helpType='explanation', demonstratedQuestions=[]),
                        message='' if action else '本机工程夹具已收到工具回执，不代表真实AI教学质量。',
                        actions=[action] if action else [], state='continue' if action else 'waiting_student')
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()
        chunk = dict(model='generated-protocol-fixture', choices=[dict(delta=dict(content=json.dumps(decision, ensure_ascii=False)), finish_reason='stop')])
        self.wfile.write(('data: ' + json.dumps(chunk, ensure_ascii=False) + '\n\ndata: [DONE]\n\n').encode())


def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    programs = json.loads((Path(__file__).parent / 'fixtures/generated_interaction_programs.json').read_text(encoding='utf-8'))
    fixture.FixtureAI = GeneratedFixture
    errors = []
    restarted = None
    log = None
    with fixture.start_session(executable) as (info, api, process), sync_playwright() as runner:
        def wait(task):
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline:
                result = api('/api/learning-agent?taskId=' + task)
                if result['status'] not in ('pending', 'running'):
                    assert result['status'] in ('ready', 'waiting_student'), result.get('error')
                    return result
                time.sleep(.08)
            raise TimeoutError(task)

        try:
            course = wait(api('/api/generate-plan', dict(goal='通用生成程序接入验证', mode='deep', requestId='gi-plan'))['id'])['course']['id']
            lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='gi-start'))['task']['id'])['lesson']['id']
            recent_path = '/api/recent-courses'
            assert api(recent_path).get('resume', {}).get('id') == info['lessonId'], '仅备课不改变继续学习入口'
            api('/api/learning-agent/control', dict(command='enter_lesson', lessonId=lesson))
            api('/api/learning-agent/control', dict(command='enter_lesson', lessonId=info['lessonId']))
            assert api(recent_path)['resume']['id'] == info['lessonId'], '同日重返已访问课时后应立即切换入口'
            # 模拟从旧版数据升级，保留访问记录，只移除新增的最后课时指针。
            with closing(sqlite3.connect(info['database'])) as connection, connection:
                removed = connection.execute('DELETE FROM ProfileMeta WHERE key = ?',
                                             ('agent-last-entered-lesson:local-profile',))
                assert removed.rowcount == 1
            assert api(recent_path)['resume']['id'] == lesson, '旧版按最近有效的访问记录恢复'
            api('/api/learning-agent/control', dict(command='enter_lesson', lessonId=lesson))
            query = urlencode(dict(lessonId=lesson))
            path = '/api/deep-course?' + query
            before = api(path)
            assert before['readingPosition'] == {}, '旧档案没有阅读位置时应正常打开讲义'
            content = before['content']
            version = content['version']
            page_id = content['lecture'][0]['id']
            assert all(item['type'] != 'generated_lab' for item in content['media'])

            def run_command(key, media, replacement=None, repeat=False, expected_rejection=False):
                args = dict(lessonId=lesson, view='lecture', contentId=page_id, media=media)
                if replacement:
                    args['replaceMediaId'] = replacement
                actions = [dict(id='read-generated-language', tool='read_interactive_capabilities', args=dict(types=['generated_lab'])),
                           dict(id='save-generated-program', tool='create_generated_interaction', args=args)]
                if repeat:
                    actions.append(dict(id='repeat-generated-program', tool='create_generated_interaction', args=args))
                GeneratedFixture.commands[key] = actions
                result = wait(api('/api/learning-agent/events', dict(type='chat', courseId=course, lessonId=lesson, text=key, requestId=key))['id'])
                if expected_rejection:
                    rejected = next(item['result'] for item in GeneratedFixture.receipts[key] if item['id'] == 'save-generated-program')
                    assert rejected['evaluationStatus'] == 'error' and rejected['saved'] is False
                    assert rejected['error']
                    (output / 'rejected-id-reuse.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
                    return result
                return GeneratedFixture.receipts[key]

            first = dict(programs[0], id='generated-first', title='现场编写的斜面探索')
            second = dict(programs[1], id='generated-second', title='另一段自编互动程序')
            receipts = run_command('创建现场程序', first, repeat=True)
            assert next(item['result'] for item in receipts if item['id'] == 'save-generated-program')['evaluationStatus'] == 'ready', receipts
            assert next(item['result'] for item in receipts if item['id'] == 'repeat-generated-program')['unchanged'] is True
            run_command('创建另一程序', second)
            third = dict(programs[2], id='generated-controls', title='现场组合的情境互动')
            run_command('创建选择与开关程序', third)
            written = dict(id='generated-writing', title='预测与观察', type='generated_lab', schemaVersion=1,
                           objective='写下改变斜面角度前的预测，并记录试过之后的发现。',
                           assumptions='回答用来讨论自己的观察，结论需进一步核验。',
                           variables=[], derived=[], scene=[], readouts=[], actions=[],
                           textInputs=[dict(id='prediction', label='角度变大时，你预计会发生什么？'),
                                       dict(id='observation', label='试过之后，你观察到了什么？')])
            receipts = run_command('创建课堂书写互动', written)
            assert next(item['result'] for item in receipts if item['id'] == 'save-generated-program')['evaluationStatus'] == 'ready'
            saved = api(path)
            assert saved['content']['version'] == version
            assert len(saved['content']['media']) == len(content['media']) + 4

            browser = fixture.launch_test_browser(runner)
            context = browser.new_context(viewport=dict(width=1280, height=950))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            ready = "document.getElementById('deep-course-app')?.dataset.ready === 'true'"
            practice = '/practice?' + urlencode(dict(lessonId=info['lessonId']))
            page.goto(info['base'] + practice)
            wait_for_api(page, api, recent_path, lambda result:
                         result['resume'].get('id') == info['lessonId'] and result['resume'].get('view') == 'practice')
            page.goto(info['base'] + '/')
            continuation = page.locator('#clarity-continue-link')
            expect(continuation).to_have_attribute('href', practice)
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/control') and
                                      response.request.post_data_json.get('command') == 'enter_lesson') as entry:
                continuation.click()
            assert entry.value.ok
            expect(page.locator('[data-lesson-view=practice]')).to_be_visible()
            api('/api/learning-agent/control', dict(command='enter_lesson', lessonId=lesson))
            resume = api(recent_path)['resume']
            page.goto(info['base'] + '/')
            expect(page.locator('#clarity-continue-link')).to_have_attribute('href', '/learn?' + query)
            expect(page.locator('#clarity-continue-content')).to_contain_text(resume['title'])
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            page.locator('.clarity-continue').screenshot(path=output / 'home-resume-1280.png')
            page.goto(info['base'] + '/deep-course?' + query)
            page.wait_for_function(ready)
            lab = page.locator('[data-media-id=generated-first]').first
            lab.wait_for()
            assert lab.locator('line').get_attribute('x1') == '50'
            assert lab.locator('line').get_attribute('y1') == '280'
            gravity = lab.get_by_role('spinbutton', name='重力加速度（m/s²）', exact=True)
            calls = len(GeneratedFixture.calls)
            gravity.fill('12')
            shape = lab.locator('[data-gi-index="1"]')
            shape.focus()
            shape.press('ArrowRight')
            assert lab.get_by_role('spinbutton', name='物体横坐标', exact=True).input_value() == '205'
            # 实际指针操作，验证SVG比例和留白下的坐标转换。
            lab.locator('[data-gi-index="1"]').scroll_into_view_if_needed()
            box = lab.locator('[data-gi-index="1"]').bounding_box()
            page.mouse.move(box['x'] + box['width']/2, box['y'] + box['height']/2)
            page.mouse.down()
            page.mouse.move(box['x'] + box['width']/2 + 40, box['y'] + box['height']/2, steps=3)
            page.mouse.up()
            position = float(lab.get_by_role('spinbutton', name='物体横坐标', exact=True).input_value())
            assert position > 205
            lab.get_by_role('button', name='向右移动一步', exact=True).click()
            assert abs(float(lab.get_by_role('spinbutton', name='物体横坐标', exact=True).input_value()) - position - 20) < 1e-6
            gravity.fill('')
            assert '保留上一次' in lab.get_by_role('status').inner_text()
            gravity.fill('21')
            assert lab.get_by_role('status').inner_text()
            gravity.fill('12')
            assert len(GeneratedFixture.calls) == calls, '本地操作不应逐次调用模型'
            other = page.locator('[data-media-id=generated-second]').first
            other.get_by_role('spinbutton', name='自变量', exact=True).fill('2')
            other.get_by_role('button', name='交换横纵坐标', exact=True).click()
            assert other.locator('text').text_content() == '<img src=x onerror=alert(1)>'
            assert other.locator('img,script').count() == 0
            draft = wait_for_api(page, api, path, lambda data: data.get('componentDrafts', {}).get('generated-second', {}).get('state', {}).get('values', {}).get('u') == 2)
            assert draft['componentDrafts']['generated-second']['state']['values'] == dict(u=2, px=160, py=300)
            custom = page.locator('[data-media-id=generated-controls]').first
            selection = custom.get_by_role('combobox', name='探索情境', exact=True)
            selection.focus()
            selection.press('ArrowDown')
            assert selection.input_value() == '1'
            toggle = custom.get_by_role('checkbox', name='显示辅助线', exact=True)
            toggle.check()
            assert custom.locator('line').count() == 1
            assert custom.locator('text').text_content() == '第二情境中的观察点'
            selection.select_option('2')
            toggle.uncheck()
            assert custom.locator('text,line,img,script').count() == 0
            point = custom.locator('[data-gi-index="2"]')
            point.focus()
            point.press('ArrowRight')
            assert custom.get_by_role('spinbutton', name='观察点横坐标', exact=True).input_value() == '230'
            custom.get_by_role('button', name='切换情境和辅助线', exact=True).click()
            assert selection.input_value() == '0' and toggle.is_checked()
            selection.select_option('1')
            wait_for_api(page, api, path, lambda data: data.get('componentDrafts', {}).get('generated-controls', {}).get('state', {}).get('values', {}) == dict(scenario=1, guide=1, px=230))
            assert len(GeneratedFixture.calls) == calls, '通用控件操作不应逐次请求模型'
            # 解释事件只提交原始输入；标签由服务端从保存程序重取。
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as controls_submitted:
                custom.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            controls_response = controls_submitted.value
            wait(controls_response.json()['id'])
            controls_payload = controls_response.request.post_data_json
            controls_observed = next(item['event']['mediaState']['generated-controls'] for item in reversed(GeneratedFixture.calls)
                                     if item.get('event', {}).get('mediaState', {}).get('generated-controls'))
            assert controls_observed['selectionLabels'] == dict(scenario='第二情境')
            assert controls_observed['values'] == dict(scenario=1, guide=1, px=230)
            for index, patch in enumerate([dict(selectionLabels=dict(scenario='伪造标签')), dict(values=dict(scenario=.5, guide=1, px=230)), dict(values=dict(scenario=1, guide=True, px=230))]):
                forged = copy.deepcopy(controls_payload)
                forged['requestId'] = 'gi-controls-forged-' + str(index)
                forged['mediaState']['generated-controls'].update(patch)
                try:
                    api('/api/learning-agent/events', forged)
                    raise AssertionError('伪造选择或开关状态未被拒绝')
                except HTTPError as error:
                    assert error.code in (400, 409), error.code
            writing = page.locator('[data-media-id=generated-writing]').first
            prediction = writing.get_by_role('textbox', name=written['textInputs'][0]['label'])
            observation = writing.get_by_role('textbox', name=written['textInputs'][1]['label'])
            save_writing = writing.get_by_role('button', name='保存回答')
            assert prediction.input_value() == '' and save_writing.is_disabled()
            calls = len(GeneratedFixture.calls)
            early_prediction = '  先留在本页的预测\n带符号 < > 和表情 🙂  '
            early_observation = '正在编辑，还未保存。'
            prediction.fill(early_prediction)
            observation.fill(early_observation)
            page.reload()
            page.wait_for_function(ready)
            assert prediction.input_value() == early_prediction and observation.input_value() == early_observation
            assert '已恢复未保存的回答' in writing.locator('.gi-text-status').inner_text() and save_writing.is_enabled()
            assert 'generated-writing' not in api(path).get('componentDrafts', {})
            assert len(GeneratedFixture.calls) == calls
            observation.fill('')
            prediction.fill('文' * 161)
            save_writing.click()
            assert '480字节' in writing.locator('.gi-text-status').inner_text()
            assert 'generated-writing' not in api(path).get('componentDrafts', {})
            original_prediction = '  角度更大，我预计物体更快。\n保留符号 < > 与表情 🙂  '
            original_observation = '拉动之后，第二次的变化更明显。'
            held_writes = []
            draft_url = '**/api/deep-course/component-draft'

            def hold_writing(route):
                if route.request.post_data_json['componentId'] == 'generated-writing':
                    held_writes.append(route)
                else:
                    route.continue_()

            page.route(draft_url, hold_writing)
            prediction.fill(original_prediction)
            save_writing.click()
            assert writing.locator('.gi-text-status').inner_text() == '正在保存回答…'
            deadline = time.monotonic() + 8
            while not held_writes and time.monotonic() < deadline:
                page.wait_for_timeout(25)
            assert len(held_writes) == 1
            assert 'generated-writing' not in api(path).get('componentDrafts', {})
            first_packet = held_writes[0].request.post_data_json
            held_writes[0].fulfill(status=503, content_type='application/json', body='{}')
            writing.get_by_text('回答暂未确认保存。', exact=False).wait_for()
            save_writing.click()
            deadline = time.monotonic() + 8
            while len(held_writes) < 2 and time.monotonic() < deadline:
                page.wait_for_timeout(25)
            assert len(held_writes) == 2 and held_writes[1].request.post_data_json == first_packet
            assert writing.locator('.gi-text-status').inner_text() == '正在保存回答…'
            held_writes[1].continue_()
            page.unroute(draft_url, hold_writing)
            writing.get_by_text('已保存回答', exact=True).wait_for()
            draft = wait_for_api(page, api, path, lambda data: 'generated-writing' in data.get('componentDrafts', {}))
            answer_draft = draft['componentDrafts']['generated-writing']
            assert answer_draft['state']['textValues'] == dict(prediction=original_prediction, observation='')
            assert answer_draft['trace']['totalChanges'] == 1
            observation.fill(original_observation)
            assert len(GeneratedFixture.calls) == calls, '填写与保存回答不应请求模型'
            assert writing.locator('img,script').count() == 0
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as text_submitted:
                writing.get_by_role('button', name='请老师解释当前结果').click()
            text_response = text_submitted.value
            assert text_response.status == 202, text_response.text()
            wait(text_response.json()['id'])
            text_observed = next(item['event']['mediaState']['generated-writing'] for item in reversed(GeneratedFixture.calls)
                                 if item.get('event', {}).get('mediaState', {}).get('generated-writing'))
            student_text = {item['id']: dict(label=item['label'], text=answer)
                            for item, answer in zip(written['textInputs'], (original_prediction, original_observation))}
            assert text_observed['studentText'] == student_text and text_observed['scoringEligible'] is False
            text_trace = next(item['traceRead'] for item in reversed(GeneratedFixture.calls)
                              if item.get('traceRead', {}).get('componentId') == 'generated-writing')
            assert text_trace['events'][-1]['observation']['studentText'] == student_text
            assert text_trace['events'][-1]['kind'] == 'explain'
            (output / 'written-trace.json').write_text(json.dumps(text_trace, ensure_ascii=False, indent=2), encoding='utf-8')
            forged_text = copy.deepcopy(text_response.request.post_data_json)
            forged_text['requestId'] = 'gi-forged-written-label'
            forged_text['mediaState']['generated-writing']['studentText'] = student_text
            try:
                api('/api/learning-agent/events', forged_text)
                raise AssertionError('伪造的文字回执未被拒绝')
            except HTTPError as error:
                assert error.code in (400, 409), error.code
            wait_for_api(page, api, path, lambda data: data.get('componentDrafts', {}).get('generated-writing', {}).get('state', {}).get('textValues', {}).get('observation') == original_observation)
            finish_writing = writing.get_by_role('button', name='完成探索，继续教学')
            calls = len(GeneratedFixture.calls)
            observation.fill('文' * 161)
            finish_writing.click()
            assert '480字节' in writing.locator('.gi-text-status').inner_text()
            assert len(GeneratedFixture.calls) == calls, '无效回答不能结束探索'
            final_observation = original_observation + '\n我会再做一次来核对。'
            observation.fill(final_observation)
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as finish_submitted:
                finish_writing.click()
            finish_response = finish_submitted.value
            assert finish_response.status == 202, finish_response.text()
            wait(finish_response.json()['id'])
            finish_trace = next(item['traceRead'] for item in reversed(GeneratedFixture.calls)
                                if item.get('traceRead', {}).get('componentId') == 'generated-writing')
            assert finish_trace['events'][-1]['kind'] == 'finish'
            assert finish_trace['events'][-1]['observation']['studentText']['observation']['text'] == final_observation
            wait_for_api(page, api, path, lambda data: data.get('componentDrafts', {}).get('generated-writing', {}).get('state', {}).get('textValues', {}).get('observation') == final_observation)
            page.screenshot(path=output / 'classroom-1280.png')
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as submitted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            response = submitted.value
            assert response.status == 202, response.text()
            wait(response.json()['id'])
            payload = response.request.post_data_json
            observed = next(item['event']['mediaState']['generated-first'] for item in reversed(GeneratedFixture.calls)
                            if item.get('event', {}).get('mediaState', {}).get('generated-first'))
            assert observed['values']['gravity'] == 12 and observed['evaluationStatus'] == 'ready'
            assert observed['resultSource'] == 'interpreted_ai_rules' and observed['scoringEligible'] is False
            trace = next(item['traceRead'] for item in reversed(GeneratedFixture.calls) if item.get('traceRead', {}).get('componentId') == 'generated-first')
            assert trace['resultSource'] == 'interpreted_ai_rules'
            assert trace['events'][-1]['observation']['values']['gravity'] == 12
            (output / 'component-trace.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2), encoding='utf-8')
            for patch in [dict(score=100), dict(contentVersion=999), dict(derived=dict(acceleration=999))]:
                forged = copy.deepcopy(payload)
                forged['requestId'] = 'gi-forged-' + next(iter(patch))
                forged['mediaState']['generated-first'].update(patch)
                try:
                    api('/api/learning-agent/events', forged)
                    raise AssertionError('伪造结果未被拒绝')
                except HTTPError as error:
                    assert error.code in (400, 409), error.code
            revised = dict(first, id='generated-revised', title='局部修订的现场程序')
            revised['objective'] += '（局部修订）'
            receipts = run_command('局部修订程序', revised, 'generated-first', repeat=True)
            assert next(item['result'] for item in receipts if item['id'] == 'repeat-generated-program')['unchanged'] is True
            after = api(path)
            assert after['content']['version'] == version
            assert all(item['id'] != 'generated-first' for item in after['content']['media'])
            assert after['componentDrafts']['generated-second']['state']['values']['u'] == 2
            rejected = run_command('拒绝复用旧程序标识', first, expected_rejection=True)
            assert rejected['status'] == 'waiting_student', '单个互动校验失败仍可继续文字教学'
            assert all(item['id'] != 'generated-first' for item in api(path)['content']['media'])
            assert api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            reading = page.locator('#dc-reading')
            assert reading.evaluate('(node) => (node.scrollTop = 180, node.scrollTop)') == 180
            wait_for_api(page, api, path, lambda result: result.get('readingPosition', {}).get('lectureTop') == 180)
            fixture.open_learning_menu(page).locator('#dc-tab-slides').click()
            fixture.open_learning_menu(page).locator('#dc-slide-next').click()
            page.keyboard.press('Escape')
            expect(page.locator('#dc-slide-count')).to_have_text('2 / 2')
            expect(page.locator('.dc-slide h2')).to_have_text(content['slides'][1]['title'])
            wait_for_api(page, api, path, lambda result: result.get('readingPosition', {}).get('view') == 'slides'
                         and result['readingPosition'].get('slide') == 1
                         and result['readingPosition'].get('lectureTop') == 180)
            position_url = info['base'] + '/api/deep-course/reading-position'
            rejected = page.request.post(position_url, data=dict(lessonId=lesson, contentVersion=version - 1,
                                                                  position=dict(lectureTop=0)))
            assert rejected.status == 409, rejected.text()
            rejected = page.request.post(position_url, data=dict(lessonId=lesson, contentVersion=version,
                                                                  position=dict(lectureTop=-1)))
            assert rejected.status == 409, rejected.text()
            assert api(path)['readingPosition']['lectureTop'] == 180
            # 旧端口仍在占用期间为重启实例选一个不同的端口。
            with socket.socket() as listener:
                listener.bind(('127.0.0.1', 0))
                new_port = listener.getsockname()[1]
            assert str(new_port) != info['base'].rsplit(':', 1)[1]
            new_base = f'http://127.0.0.1:{new_port}'
            context.close()
            process.terminate()
            process.wait(timeout=20)
            env = dict(os.environ, DATABASE_PATH=info['database'], PORT=str(new_port), HOST='127.0.0.1',
                       AI_BASE_URL=info['fixture'] + '/v1', AI_API_KEY='fictional-fixture-key', AI_MODEL='fixture-generated', GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            env.update(BOCHA_API_KEY='', DEEPSEEK_SEARCH_API_KEY='', DEEPSEEK_API_KEY='', BOCHA_BASE_URL=env['AI_BASE_URL'], DEEPSEEK_SEARCH_BASE_URL=env['AI_BASE_URL'])
            log = (output / 'restarted-service.log').open('wb')
            restarted = subprocess.Popen([str(Path(executable).resolve())], cwd=info['runtimeDirectory'], env=env, stdout=log, stderr=log,
                                         creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
            deadline = time.monotonic() + 30
            while True:
                assert restarted.poll() is None
                try:
                    with urlopen(new_base + '/health', timeout=2):
                        pass
                    break
                except OSError:
                    if time.monotonic() >= deadline:
                        raise
                    time.sleep(.1)
            context = browser.new_context(viewport=dict(width=390, height=950))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.add_init_script('window.initialStorageSize=localStorage.length')
            page.goto(new_base + '/')
            continuation = page.locator('#clarity-continue-link')
            expect(continuation).to_have_attribute('href', '/learn?' + query)
            expect(continuation).to_have_accessible_name('继续学习')
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            page.locator('.clarity-continue').screenshot(path=output / 'home-resume-390.png')
            continuation.click()
            page.wait_for_url(new_base + '/learn?' + query)
            page.wait_for_function(ready)
            assert page.evaluate('window.initialStorageSize') == 0
            expect(page.locator('#dc-slide-count')).to_have_text('2 / 2')
            expect(page.locator('.dc-slide h2')).to_have_text(content['slides'][1]['title'])
            restored = page.request.get(new_base + path).json()['readingPosition']
            assert restored['lectureTop'] == 180, restored
            fixture.open_learning_menu(page).locator('#dc-tab-lecture').click()
            page.wait_for_function("document.getElementById('dc-reading').scrollTop === 180", timeout=5000)
            assert page.locator('[data-media-id=generated-first]').count() == 0
            assert page.locator('[data-media-id=generated-revised]').first.locator('.generated-interaction').count() == 1
            other = page.locator('[data-media-id=generated-second]').first
            assert other.get_by_role('spinbutton', name='自变量', exact=True).input_value() == '2'
            assert other.locator('circle').get_attribute('cx') == '160' and other.locator('circle').get_attribute('cy') == '300'
            custom = page.locator('[data-media-id=generated-controls]').first
            assert custom.get_by_role('combobox', name='探索情境', exact=True).input_value() == '1'
            assert custom.get_by_role('checkbox', name='显示辅助线', exact=True).is_checked()
            assert custom.locator('[data-gi-index="2"]').get_attribute('cx') == '230'
            assert custom.locator('line').count() == 1
            writing = page.locator('[data-media-id=generated-writing]').first
            assert writing.get_by_role('textbox', name=written['textInputs'][0]['label']).input_value() == original_prediction
            assert writing.get_by_role('textbox', name=written['textInputs'][1]['label']).input_value() == final_observation
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
            assert other.evaluate('(element)=>element.scrollWidth<=element.clientWidth+1')
            page.screenshot(path=output / 'classroom-restarted-390.png')
            # 使用同一真实页面资源完整显示组件，避免课堂滚动祖先裁切截图。
            for width in (1280,390):
                page.set_viewport_size(dict(width=width,height=1100))
                page.goto(new_base + '/interactive-labs.html')
                page.wait_for_function('!!window.GangyiGeneratedInteraction')
                page.evaluate('''config=>{document.body.replaceChildren();const host=document.createElement('main');host.style.cssText='max-width:900px;margin:24px auto;padding:20px';document.body.append(host);window.instance=GangyiGeneratedInteraction.mount(host,config,{contentVersion:1});}''',third)
                page.get_by_role('combobox', name='探索情境', exact=True).select_option('1')
                page.get_by_role('checkbox', name='显示辅助线', exact=True).check()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                assert page.locator('.gi-scene text').evaluate('(element)=>parseFloat(getComputedStyle(element).fontSize)*element.getScreenCTM().a>=13.99')
                page.screenshot(path=output / ('generated-full-' + str(width) + '.png'),full_page=True)
                page.evaluate('''data=>{window.instance.destroy();window.instance=GangyiGeneratedInteraction.mount(document.querySelector('main'),data.config,{contentVersion:1,state:data.state,onExplain:()=>{}});}''',
                              dict(config=written, state=dict(schemaVersion=1, contentVersion=1, values={},
                                                            textValues=dict(prediction=original_prediction, observation=original_observation))))
                page.get_by_role('textbox', name=written['textInputs'][0]['label']).focus()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                assert page.locator('textarea').first.evaluate('(element)=>element.getBoundingClientRect().width<=element.parentElement.clientWidth+1')
                assert page.locator('textarea').first.evaluate('(element)=>getComputedStyle(element).outlineStyle!=="none"')
                page.screenshot(path=output / ('generated-writing-' + str(width) + '.png'),full_page=True)
            # 同时赋值中一个非法离散值必须整笔拒绝，不能只提交另一变量。
            invalid_action = copy.deepcopy(third)
            invalid_action['actions'] = [dict(label='无效赋值工程检查', set=dict(scenario=.5, guide=0, px=500))]
            page.evaluate('''config=>{window.instance.destroy();window.instance=GangyiGeneratedInteraction.mount(document.querySelector('main'),config,{contentVersion:1});}''', invalid_action)
            page.get_by_role('button', name='无效赋值工程检查', exact=True).click()
            assert page.evaluate('window.instance.getState().values') == dict(scenario=0, guide=0, px=220)
            assert page.get_by_role('status').inner_text()
            page.get_by_role('button', name='重置探索', exact=True).click()
            assert not page.get_by_role('status').is_visible()
            # 图形因自身坐标变化隐藏时，键盘操作不能对已移除节点调用focus。
            disappearing = copy.deepcopy(third)
            disappearing['scene'][2]['when'] = ['lt', 'px', 230]
            page.evaluate('''config=>{window.instance.destroy();window.instance=GangyiGeneratedInteraction.mount(document.querySelector('main'),config,{contentVersion:1});}''', disappearing)
            page.locator('[data-gi-index="2"]').press('ArrowRight')
            assert page.locator('[data-gi-index="2"]').count() == 0
            assert page.evaluate('window.instance.getState().values.px') == 230
            assert page.evaluate('''config=>{let changes=0;const host=document.createElement('div');document.body.append(host);const instance=GangyiGeneratedInteraction.mount(host,config,{onChange:()=>changes++});const input=host.querySelector('input');instance.destroy();input.dispatchEvent(new Event('input'));host.remove();return changes===0;}''',first)
            assert not errors, errors
            context.close()
            browser.close()
        except BaseException:
            (output / 'diagnostics.json').write_text(json.dumps(dict(pageErrors=errors, receipts=GeneratedFixture.receipts), ensure_ascii=False, indent=2), encoding='utf-8')
            try:
                page.screenshot(path=output / 'failure-page.png', full_page=True, timeout=5000)
            except Exception:
                pass
            raise
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate()
                restarted.wait(timeout=20)
            if log:
                log.close()
    report = dict(passed=True,mockAIOnly=True,paidModelRequests=0,createdWithoutExistingTemplate=True,traceToolRead=True,
                  immutableIdsChecked=True,unrelatedDraftPreserved=True,sameDatabaseRestartRestored=True,
                  homeResumedAfterRestart=True,readingPositionRestoredOnNewPort=True,readingPositionRejectsInvalidOrStaleWrites=True,
                  packagedAssets=info['packagedAssets'],runtimeDirectory=info['runtimeDirectory'],
                  sameDayResumeSwitched=True,legacyVisitResumeRestored=True,quickPracticeResumed=True,
                  pointerAndKeyboardChecked=True,forgeryRejected=True,formalEvaluationsUnchanged=True,
                  discreteControlsChecked=True,conditionalSceneIndexChecked=True,selectionLabelsRecomputed=True,
                  writtenAnswersRestored=True,unsubmittedTextRestored=True,writtenSaveAcknowledged=True,
                  writtenEvidenceRead=True,writtenFinishSaved=True,
                  serviceSha256=hashlib.sha256(Path(executable).read_bytes()).hexdigest(),pageErrors=errors)
    (output / 'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(report,ensure_ascii=False))


if __name__ == '__main__':
    main(sys.argv[1],Path(sys.argv[2]).resolve())
