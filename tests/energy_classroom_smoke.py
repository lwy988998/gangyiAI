"""实际HTTP验证机械能计算、模型上下文与同库重启，教学模型使用本机夹具。"""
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

def main(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    DeepFixture.include_labs=True; DeepFixture.energy_lab=True; DeepFixture.read_latest_activity=True; fixture.FixtureAI=DeepFixture
    errors=[]; restarted=None; log=None
    with fixture.start_session(executable) as (info,api,process), sync_playwright() as runner:
        def wait(task):
            deadline=time.monotonic()+90
            while time.monotonic()<deadline:
                result=api('/api/learning-agent?taskId='+task)
                if result['status'] not in ('pending','running'):
                    assert result['status'] in ('ready','waiting_student'),result.get('error')
                    return result
                time.sleep(.08)
            raise TimeoutError(task)
        try:
            course=wait(api('/api/generate-plan',dict(goal='机械能组件协议验证',mode='deep',requestId='energy-plan'))['id'])['course']['id']
            lesson=wait(api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='energy-start'))['task']['id'])['lesson']['id']
            query=urlencode(dict(lessonId=lesson));path='/api/deep-course?'+query;before=api(path)
            browser=fixture.launch_test_browser(runner);context=browser.new_context(viewport=dict(width=1280,height=950))
            page=context.new_page();page.on('pageerror',lambda error:errors.append(str(error)))
            ready="document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            lab=page.locator('[data-media-id=energy-lab]').first
            calls=len(DeepFixture.calls)
            lab.get_by_role('spinbutton',name='质量（kg）',exact=True).fill('4')
            lab.get_by_role('spinbutton',name='候选高度（m）',exact=True).fill('5')
            lab.get_by_role('spinbutton',name='额外非保守功（J）',exact=True).fill('40')
            assert '236 J' in lab.locator('.il-lab-result').inner_text()
            assert len(DeepFixture.calls)==calls,'参数变化不能逐次调用模型'
            def submit():
                with page.expect_response(lambda r:r.url.endswith('/api/learning-agent/events') and r.request.method=='POST') as submitted:
                    lab.get_by_role('button',name='请老师解释当前结果',exact=True).click()
                response=submitted.value;assert response.status==202,response.text();wait(response.json()['id'])
                call=next(x for x in reversed(DeepFixture.calls) if isinstance(x,dict) and x.get('event',{}).get('mediaState',{}).get('energy-lab'))
                return response.request.post_data_json,call
            payload,call=submit();observed=call['event']['mediaState']['energy-lab']
            assert observed['kineticJ']==236 and observed['candidatePotentialJ']==196 and observed['mechanicalJ']==432
            assert math.isclose(observed['speedMps'],math.sqrt(118)) and observed['scoringEligible'] is False
            assert observed['resultSource']=='program_calculation' and observed['energyUnit']=='J'
            assert '必要条件' in call['event']['text'] and '没有对应速率或物理动能' in call['event']['text']
            trace=next(x['traceRead'] for x in reversed(DeepFixture.calls) if isinstance(x,dict) and x.get('traceRead',{}).get('componentId')=='energy-lab')
            (output/'component-trace.json').write_text(json.dumps(trace,ensure_ascii=False,indent=2),encoding='utf-8')
            # 工具显式分页读取最后一步，不能把第一页的早期参数误当作当前状态。
            assert trace['events'] and trace['events'][0]['observation']['kineticJ']==236
            assert trace['offset']==trace['storedEvents']-1 and trace['hasMore'] is False
            forged=copy.deepcopy(payload);forged['requestId']='energy-forged-gravity';forged['mediaState']['energy-lab']['gravityMps2']=20
            calls=len(DeepFixture.calls)
            try:api('/api/learning-agent/events',forged);raise AssertionError('服务端接受了学生替换固定重力')
            except HTTPError as error:assert error.code in (400,409),error.code
            assert len(DeepFixture.calls)==calls
            lab.get_by_role('spinbutton',name='质量（kg）',exact=True).fill('2')
            lab.get_by_role('spinbutton',name='候选高度（m）',exact=True).fill('20')
            lab.get_by_role('spinbutton',name='额外非保守功（J）',exact=True).fill('0')
            _,call=submit();observed=call['event']['mediaState']['energy-lab']
            assert observed['energyFeasible'] is False and observed['energyDeficitJ']==196
            assert observed['kineticJ'] is None and observed['speedMps'] is None
            # 已提交不可行状态后，再保存不同的未提交可行草稿。
            lab.get_by_role('spinbutton',name='额外非保守功（J）',exact=True).fill('200')
            saved=wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('energy-lab',{}).get('state',{}).get('nonConservativeWorkJ')==200)
            assert saved['lesson']['evaluations']==before['lesson']['evaluations']
            context.close();process.terminate();process.wait(timeout=20)
            env=dict(os.environ,DATABASE_PATH=info['database'],PORT=info['base'].rsplit(':',1)[1],HOST='127.0.0.1',
                     AI_BASE_URL=info['fixture']+'/v1',AI_API_KEY='fictional-fixture-key',AI_MODEL='fixture-v560',GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            log=(output/'restarted-service.log').open('wb')
            restarted=subprocess.Popen([str(Path(executable).resolve())],cwd=Path(info['runtimeDirectory']),env=env,stdout=log,stderr=log,
                                       creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            deadline=time.monotonic()+30
            while True:
                assert restarted.poll() is None,'隔离服务重启失败'
                try:api('/health');break
                except OSError:
                    if time.monotonic()>=deadline:raise
                    time.sleep(.1)
            context=browser.new_context(viewport=dict(width=390,height=950));page=context.new_page();page.on('pageerror',lambda e:errors.append(str(e)))
            page.add_init_script('window.initialStorageSize=localStorage.length');page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            assert page.evaluate('window.initialStorageSize')==0
            lab=page.locator('[data-media-id=energy-lab]').first
            assert lab.get_by_role('spinbutton',name='候选高度（m）',exact=True).input_value()=='20'
            assert lab.get_by_role('spinbutton',name='额外非保守功（J）',exact=True).input_value()=='200'
            assert '对应动能 4 J，速率大小 2 m/s' in lab.locator('.il-lab-result').inner_text()
            assert api(path)['lesson']['evaluations']==before['lesson']['evaluations']
            lab.screenshot(path=output/'energy-restarted-390.png')
            assert not errors,errors;context.close();browser.close()
        finally:
            if restarted and restarted.poll() is None:restarted.terminate();restarted.wait(timeout=20)
            if log:log.close()
    report=dict(passed=True,mockAIOnly=True,paidModelRequests=0,serverRecalculated=True,traceToolRead=True,
                infeasibleNullInModelContext=True,configurationForgeryRejected=True,unsubmittedStateRestoredAfterRestart=True,
                newBrowserRestored=True,formalEvaluationsUnchanged=True,pageErrors=errors,executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main(sys.argv[1],Path(sys.argv[2]).resolve())
