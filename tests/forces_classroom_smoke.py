"""受力实验的真实HTTP接入、浏览器操作与同库重启；仅用本机教学夹具。"""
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
    DeepFixture.force_lab = True
    DeepFixture.read_latest_activity = True
    fixture.FixtureAI = DeepFixture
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
            course = wait(api('/api/generate-plan', dict(goal='受力与摩擦组件协议验证', mode='deep', requestId='forces-plan'))['id'])['course']['id']
            lesson = wait(api('/api/deep-course/start', dict(courseId=course, phaseIndex=1, topicIndex=1, requestId='forces-start'))['task']['id'])['lesson']['id']
            query = urlencode(dict(lessonId=lesson))
            path = '/api/deep-course?' + query
            before = api(path)
            browser = fixture.launch_test_browser(runner)
            context = browser.new_context(viewport=dict(width=1280, height=950))
            page = context.new_page()
            page.on('pageerror', lambda error: errors.append(str(error)))
            ready = "document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base'] + '/deep-course?' + query)
            page.wait_for_function(ready)
            lab = page.locator('[data-media-id=force-lab]').first
            force = lab.get_by_role('spinbutton', name='水平拉力（N，向右为正）', exact=True)
            result = lab.locator('.il-lab-result')
            assert '保持静止' in result.inner_text() and '实际静摩擦力 -5 N' in result.inner_text()
            calls = len(DeepFixture.calls)
            force.fill('8')
            assert '达到静摩擦极限' in result.inner_text()
            force.fill('10')
            assert '合力 4 N，加速度 2 m/s²' in result.inner_text()
            force.press('ArrowUp')
            assert force.input_value() == '10.1'
            force.press('ArrowDown')
            assert force.input_value() == '10'
            # 空值、越界值及系数颠倒不能覆盖最后一个有效探索。
            force.fill('')
            assert '请填写范围内的数值' in lab.get_by_role('status').inner_text()
            assert '合力 4 N' in result.inner_text()
            force.fill('101')
            assert '超出输入范围' in lab.get_by_role('status').inner_text()
            force.fill('10')
            kinetic = lab.get_by_role('spinbutton', name='动摩擦系数 μk', exact=True)
            kinetic.fill('0.5')
            assert '不能大于' in lab.get_by_role('status').inner_text()
            assert '合力 4 N' in result.inner_text()
            kinetic.fill('0.3')
            lab.get_by_role('button', name='重置探索', exact=True).click()
            assert force.input_value() == '5' and '保持静止' in result.inner_text()
            force.fill('10')
            assert len(DeepFixture.calls) == calls, '参数变化不能逐次调用模型'
            # 课堂包含滚动容器；保存实际视口，避免元素截图被祖先裁切后留下空白。
            page.screenshot(path=output / 'forces-classroom-1280.png')
            with page.expect_response(lambda response: response.url.endswith('/api/learning-agent/events') and response.request.method == 'POST') as submitted:
                lab.get_by_role('button', name='请老师解释当前结果', exact=True).click()
            response = submitted.value
            assert response.status == 202, response.text()
            wait(response.json()['id'])
            payload = response.request.post_data_json
            call = next(item for item in reversed(DeepFixture.calls) if isinstance(item, dict) and item.get('event', {}).get('mediaState', {}).get('force-lab'))
            observed = call['event']['mediaState']['force-lab']
            assert observed['regime'] == 'starts_sliding' and observed['frictionForceN'] == -6
            assert observed['netForceN'] == 4 and observed['accelerationMps2'] == 2
            assert observed['normalForceN'] == 20 and observed['weightN'] == 20
            assert observed['scoringEligible'] is False and observed['resultSource'] == 'program_calculation'
            assert '静摩擦不总等于最大值' in call['event']['text'] and '不推断后续速度' in call['event']['text']
            trace = next(item['traceRead'] for item in reversed(DeepFixture.calls) if isinstance(item, dict) and item.get('traceRead', {}).get('componentId') == 'force-lab')
            assert trace['events'] and trace['events'][0]['observation']['netForceN'] == 4
            assert trace['offset'] == trace['storedEvents'] - 1 and trace['hasMore'] is False
            (output / 'component-trace.json').write_text(json.dumps(trace, ensure_ascii=False, indent=2), encoding='utf-8')
            calls = len(DeepFixture.calls)
            for name, patch in [('gravity', {'gravityMps2': 20}), ('result', {'netForceN': 999}),
                                ('score', {'score': 100}), ('version', {'contentVersion': 999})]:
                forged = copy.deepcopy(payload)
                forged['requestId'] = 'forces-forged-' + name
                forged['mediaState']['force-lab'].update(patch)
                try:
                    api('/api/learning-agent/events', forged)
                    raise AssertionError('服务端接受伪造状态：' + name)
                except HTTPError as error:
                    assert error.code in (400, 409), error.code
            assert len(DeepFixture.calls) == calls
            force.fill('-10')
            assert '开始向左滑动' in result.inner_text() and '合力 -4 N，加速度 -2 m/s²' in result.inner_text()
            saved = wait_for_api(page, api, path, lambda data: data.get('componentDrafts', {}).get('force-lab', {}).get('state', {}).get('appliedForceN') == -10)
            assert saved['lesson']['evaluations'] == before['lesson']['evaluations']
            context.close()
            process.terminate()
            process.wait(timeout=20)
            env = dict(os.environ, DATABASE_PATH=info['database'], PORT=info['base'].rsplit(':', 1)[1], HOST='127.0.0.1',
                       AI_BASE_URL=info['fixture'] + '/v1', AI_API_KEY='fictional-fixture-key', AI_MODEL='fixture-v560', GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            env.update(BOCHA_API_KEY='', DEEPSEEK_SEARCH_API_KEY='', DEEPSEEK_API_KEY='',
                       BOCHA_BASE_URL=env['AI_BASE_URL'], DEEPSEEK_SEARCH_BASE_URL=env['AI_BASE_URL'])
            log = (output / 'restarted-service.log').open('wb')
            restarted = subprocess.Popen([str(Path(executable).resolve())], cwd=Path(info['runtimeDirectory']), env=env, stdout=log, stderr=log,
                                         creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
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
            lab = page.locator('[data-media-id=force-lab]').first
            assert lab.get_by_role('spinbutton', name='水平拉力（N，向右为正）', exact=True).input_value() == '-10'
            assert '合力 -4 N，加速度 -2 m/s²' in lab.locator('.il-lab-result').inner_text()
            assert lab.evaluate('(element)=>element.scrollWidth<=element.clientWidth+1'), '窄屏组件横向溢出'
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1'), '窄屏课堂横向溢出'
            assert api(path)['lesson']['evaluations'] == before['lesson']['evaluations']
            page.screenshot(path=output / 'forces-restarted-390.png')
            # 同页面验证销毁取消监听，不再产生失效组件的状态回调。
            assert page.evaluate('''() => {
                const host=document.createElement('div');document.body.append(host);let changes=0;
                const instance=GangyiInteractiveForces.mount(host,{type:'force_lab'},{contentVersion:1,onChange:()=>changes++});
                const input=host.querySelector('input');instance.destroy();input.value='3';
                input.dispatchEvent(new Event('input',{bubbles:true}));host.remove();return changes===0;
            }''')
            assert not errors, errors
            context.close()
            browser.close()
        except BaseException:
            # 尽力保留失败页面；采集错误不能替换原始失败。
            try:
                page.screenshot(path=output / 'failure-page.png', full_page=True, timeout=5000)
                (output / 'failure-page.html').write_text(page.content(), encoding='utf-8')
            except Exception:
                pass
            raise
        finally:
            if restarted and restarted.poll() is None:
                restarted.terminate()
                restarted.wait(timeout=20)
            if log:
                log.close()
    report = dict(passed=True, mockAIOnly=True, paidModelRequests=0, serverRecalculated=True, traceToolRead=True,
                  keyboardAndInvalidInputChecked=True, staticLimitChecked=True, forgeryRejected=True,
                  unsubmittedStateRestoredAfterRestart=True, newBrowserRestored=True, formalEvaluationsUnchanged=True,
                  pageErrors=errors, executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(sys.argv[1], Path(sys.argv[2]).resolve())
