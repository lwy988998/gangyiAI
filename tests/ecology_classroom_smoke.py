"""真实服务验证生态参数计算、模型上下文和同库重启；模型仍为本机协议夹具。"""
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
    DeepFixture.include_labs=True; DeepFixture.ecology_lab=True; fixture.FixtureAI=DeepFixture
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
            course=wait(api('/api/generate-plan',dict(goal='生态能量组件协议验证',mode='deep',requestId='ecology-plan'))['id'])['course']['id']
            task=api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='ecology-start'))['task']['id']
            lesson=wait(task)['lesson']['id'];query=urlencode(dict(lessonId=lesson));path='/api/deep-course?'+query
            before=api(path);browser=fixture.launch_test_browser(runner);context=browser.new_context(viewport=dict(width=1280,height=950))
            page=context.new_page();page.on('pageerror',lambda error:errors.append(str(error)))
            ready="document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            lab=page.locator('[data-media-id=ecology-lab]').first
            assert '200' in lab.locator('.il-lab-result').inner_text()
            calls=len(DeepFixture.calls)
            lab.get_by_role('spinbutton',name='生产者净生产能量',exact=True).fill('20000')
            lab.get_by_role('spinbutton',name='生产者至初级消费者效率（%）',exact=True).fill('20')
            lab.get_by_role('spinbutton',name='初级消费者至次级消费者效率（%）',exact=True).fill('30')
            assert '1,200' in lab.locator('.il-lab-result').inner_text()
            assert len(DeepFixture.calls)==calls,'参数变化不能逐次调用模型'
            with page.expect_response(lambda response:response.url.endswith('/api/learning-agent/events') and response.request.method=='POST') as submitted:
                lab.get_by_role('button',name='请老师解释当前结果',exact=True).click()
            response=submitted.value;assert response.status==202,response.text();payload=response.request.post_data_json;wait(response.json()['id'])
            call=next(item for item in reversed(DeepFixture.calls) if isinstance(item,dict) and item.get('event',{}).get('mediaState',{}).get('ecology-lab'))
            observed=call['event']['mediaState']['ecology-lab']
            assert observed['energies']==[20000,4000,1200] and observed['notTransferred']==[16000,2800]
            assert observed['energyUnit']=='kJ/(m²·年)' and observed['dataKind']=='illustrative_not_observed'
            assert observed['scoringEligible'] is False and observed['resultSource']=='program_calculation'
            assert '10%不是定律' in call['event']['text'] and '差额不全是热' in call['event']['text']
            trace=next(item['traceRead'] for item in reversed(DeepFixture.calls) if isinstance(item,dict) and item.get('traceRead',{}).get('componentId')=='ecology-lab')
            assert trace['events'] and trace['events'][0]['observation']['dataKind']=='illustrative_not_observed'
            forged=copy.deepcopy(payload);forged['requestId']='ecology-forged-levels';forged['mediaState']['ecology-lab']['levels']=5
            calls=len(DeepFixture.calls)
            try:
                api('/api/learning-agent/events',forged);raise AssertionError('服务端接受了学生替换营养级配置')
            except HTTPError as error:assert error.code in (400,409),error.code
            assert len(DeepFixture.calls)==calls
            wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('ecology-lab',{}).get('state',{}).get('transferPercents')==[20,30])
            # 提交解释后再作不同的未提交操作，不能靠已提交活动掩盖草稿丢失。
            lab.get_by_role('spinbutton',name='生产者净生产能量',exact=True).fill('30000')
            saved=wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('ecology-lab',{}).get('state',{}).get('producerEnergy')==30000)
            assert saved['lesson']['evaluations']==before['lesson']['evaluations']
            context.close();process.terminate();process.wait(timeout=20)
            env=dict(os.environ,DATABASE_PATH=info['database'],PORT=info['base'].rsplit(':',1)[1],HOST='127.0.0.1',
                     AI_BASE_URL=info['fixture']+'/v1',AI_API_KEY='fictional-fixture-key',AI_MODEL='fixture-v560',GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            log=(output/'restarted-service.log').open('wb')
            restarted=subprocess.Popen([str(Path(executable).resolve())],cwd=Path(__file__).resolve().parents[1],env=env,stdout=log,stderr=log,
                                       creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            deadline=time.monotonic()+30
            while True:
                assert restarted.poll() is None,'隔离服务重启失败'
                try:api('/health');break
                except OSError:
                    if time.monotonic()>=deadline:raise
                    time.sleep(.1)
            context=browser.new_context(viewport=dict(width=390,height=950));page=context.new_page();page.on('pageerror',lambda error:errors.append(str(error)))
            page.add_init_script('window.initialStorageSize=localStorage.length');page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            assert page.evaluate('window.initialStorageSize')==0
            lab=page.locator('[data-media-id=ecology-lab]').first
            assert lab.get_by_role('spinbutton',name='生产者净生产能量',exact=True).input_value()=='30000'
            assert '1,800' in lab.locator('.il-lab-result').inner_text()
            assert api(path)['componentDrafts']['ecology-lab']['state']['transferPercents']==[20,30]
            assert api(path)['lesson']['evaluations']==before['lesson']['evaluations']
            lab.screenshot(path=output/'ecology-restarted-390.png')
            assert not errors,errors;context.close();browser.close()
        finally:
            if restarted and restarted.poll() is None:restarted.terminate();restarted.wait(timeout=20)
            if log:log.close()
    report=dict(passed=True,mockAIOnly=True,paidModelRequests=0,serverRecalculated=True,traceToolRead=True,
                configurationForgeryRejected=True,unsubmittedStateRestoredAfterRestart=True,newBrowserRestored=True,
                formalEvaluationsUnchanged=True,pageErrors=errors,executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__': main(sys.argv[1],Path(sys.argv[2]).resolve())
