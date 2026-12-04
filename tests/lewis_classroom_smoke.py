"""真实HTTP验证Lewis操作上下文与同库重启；不冒充真实化学教学。"""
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

def main(executable,output):
    output.mkdir(parents=True,exist_ok=False)
    DeepFixture.include_labs=True;DeepFixture.lewis_lab=True;DeepFixture.read_latest_activity=True;fixture.FixtureAI=DeepFixture
    errors=[];restarted=None;log=None
    with fixture.start_session(executable) as (info,api,process),sync_playwright() as runner:
        def wait(task):
            deadline=time.monotonic()+90
            while time.monotonic()<deadline:
                result=api('/api/learning-agent?taskId='+task)
                if result['status'] not in ('pending','running'):
                    assert result['status'] in ('ready','waiting_student'),result.get('error');return result
                time.sleep(.08)
            raise TimeoutError(task)
        try:
            course=wait(api('/api/generate-plan',dict(goal='Lewis电子式组件协议验证',mode='deep',requestId='lewis-plan'))['id'])['course']['id']
            lesson=wait(api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='lewis-start'))['task']['id'])['lesson']['id']
            query=urlencode(dict(lessonId=lesson));path='/api/deep-course?'+query;before=api(path)
            browser=fixture.launch_test_browser(runner);context=browser.new_context(viewport=dict(width=1280,height=950))
            page=context.new_page();page.on('pageerror',lambda error:errors.append(str(error)))
            ready="document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            lab=page.locator('[data-media-id=lewis-lab]').first
            bond=lambda index:lab.get_by_role('spinbutton',name=f'原子1 C—原子{index+2} O共享电子对',exact=True)
            lone=lambda index,symbol:lab.get_by_role('spinbutton',name=f'原子{index+1} {symbol}孤电子对',exact=True)
            calls=len(DeepFixture.calls)
            bond(0).fill('1');bond(1).fill('3');lone(1,'O').fill('3');lone(2,'O').fill('1')
            lab.get_by_role('combobox',name='当前原子',exact=True).select_option('1')
            assert '这两项记账条件均满足' in lab.locator('.il-lab-result').inner_text()
            assert len(DeepFixture.calls)==calls,'逐次改参数不能调用模型'
            def submit():
                with page.expect_response(lambda r:r.url.endswith('/api/learning-agent/events') and r.request.method=='POST') as submitted:
                    lab.get_by_role('button',name='请老师解释当前结果',exact=True).click()
                response=submitted.value;assert response.status==202,response.text();wait(response.json()['id'])
                call=next(x for x in reversed(DeepFixture.calls) if isinstance(x,dict) and x.get('event',{}).get('mediaState',{}).get('lewis-lab'))
                return response.request.post_data_json,call
            payload,call=submit();observed=call['event']['mediaState']['lewis-lab']
            assert observed['assignedElectrons']==16 and observed['electronDifference']==0 and observed['lewisBookkeepingConsistent'] is True
            assert observed['hasFormalChargeSeparation'] is True and observed['formalChargeSum']==0
            assert observed['selectedAtomFacts']['formalCharge']==-1 and observed['atoms'][2]['formalCharge']==1
            assert observed['scoringEligible'] is False and observed['resultSource']=='program_calculation'
            assert '稳定性' in call['event']['text'] and '形式电荷不是实际电荷' in call['event']['text']
            trace=next(x['traceRead'] for x in reversed(DeepFixture.calls) if isinstance(x,dict) and x.get('traceRead',{}).get('componentId')=='lewis-lab')
            assert trace['offset']==trace['storedEvents']-1 and trace['hasMore'] is False
            assert trace['events'][0]['observation']['selectedAtomFacts']['formalCharge']==-1
            (output/'component-trace.json').write_text(json.dumps(trace,ensure_ascii=False,indent=2),encoding='utf-8')
            forged=copy.deepcopy(payload);forged['requestId']='lewis-forged-molecule';forged['mediaState']['lewis-lab']['moleculeId']='n2'
            calls=len(DeepFixture.calls)
            try:api('/api/learning-agent/events',forged);raise AssertionError('学生替换课程固定分子被接受')
            except HTTPError as error:assert error.code in (400,409),error.code
            assert len(DeepFixture.calls)==calls
            bond(0).fill('0');bond(1).fill('0');lone(0,'C').fill('0');lone(1,'O').fill('0');lone(2,'O').fill('0')
            _,call=submit();observed=call['event']['mediaState']['lewis-lab']
            assert observed['assignedElectrons']==0 and observed['electronDifference']==-16 and observed['formalChargeSum']==16
            assert observed['lewisBookkeepingConsistent'] is False and observed['allShellTargetsMet'] is False
            # 已提交空白尝试之后，再确认不同的未提交有效草稿进入服务端。
            bond(0).fill('2');bond(1).fill('2');lone(1,'O').fill('2');lone(2,'O').fill('2')
            lab.get_by_role('combobox',name='当前原子',exact=True).select_option('2')
            def current(data):
                state=data.get('componentDrafts',{}).get('lewis-lab',{}).get('state',{})
                return state.get('bondOrders')==[2,2] and state.get('lonePairs')==[0,2,2] and state.get('selectedAtom')==2
            saved=wait_for_api(page,api,path,current);assert saved['lesson']['evaluations']==before['lesson']['evaluations']
            context.close();process.terminate();process.wait(timeout=20)
            env=dict(os.environ,DATABASE_PATH=info['database'],PORT=info['base'].rsplit(':',1)[1],HOST='127.0.0.1',AI_BASE_URL=info['fixture']+'/v1',AI_API_KEY='fictional-fixture-key',AI_MODEL='fixture-v560',GANGYI_LAUNCH_SESSION_ID='v560-ui-isolated')
            log=(output/'restarted-service.log').open('wb')
            restarted=subprocess.Popen([str(Path(executable).resolve())],cwd=Path(info['runtimeDirectory']),env=env,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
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
            lab=page.locator('[data-media-id=lewis-lab]').first
            assert bond(0).input_value()=='2' and bond(1).input_value()=='2'
            assert lab.get_by_role('combobox',name='当前原子',exact=True).input_value()=='2'
            assert '当前分配 16 个' in lab.locator('.il-lab-result').inner_text() and current(api(path))
            assert api(path)['lesson']['evaluations']==before['lesson']['evaluations']
            lab.screenshot(path=output/'lewis-restarted-390.png');assert not errors,errors;context.close();browser.close()
        finally:
            if restarted and restarted.poll() is None:restarted.terminate();restarted.wait(timeout=20)
            if log:log.close()
    report=dict(passed=True,mockAIOnly=True,paidModelRequests=0,serverRecalculated=True,formalChargeSeparationInModelContext=True,
                emptyAttemptInModelContext=True,traceLatestPageRead=True,configurationForgeryRejected=True,
                unsubmittedStateRestoredAfterRestart=True,newBrowserRestored=True,formalEvaluationsUnchanged=True,
                pageErrors=errors,executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main(sys.argv[1],Path(sys.argv[2]).resolve())
