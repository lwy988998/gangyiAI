"""真实服务校验站点元数据、缺测与同库重启；只使用非实测协议夹具和本机模拟模型。"""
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
    DeepFixture.include_labs=True;DeepFixture.climate_station=True;fixture.FixtureAI=DeepFixture
    errors=[];restarted=None;log=None
    with fixture.start_session(executable) as (info,api,process),sync_playwright() as runner:
        def wait(task):
            deadline=time.monotonic()+90
            while time.monotonic()<deadline:
                value=api('/api/learning-agent?taskId='+task)
                if value['status'] not in ('pending','running'):
                    assert value['status'] in ('ready','waiting_student'),value.get('error')
                    return value
                time.sleep(.08)
            raise TimeoutError(task)
        try:
            course=wait(api('/api/generate-plan',dict(goal='站点月数据组件协议验证',mode='deep',requestId='station-plan'))['id'])['course']['id']
            task=api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='station-start'))['task']['id']
            lesson=wait(task)['lesson']['id'];query=urlencode(dict(lessonId=lesson));path='/api/deep-course?'+query
            before=api(path);browser=fixture.launch_test_browser(runner);context=browser.new_context(viewport=dict(width=1280,height=950))
            page=context.new_page();page.on('pageerror',lambda error:errors.append(str(error)))
            ready="document.getElementById('deep-course-app').dataset.ready === 'true'"
            page.goto(info['base']+'/deep-course?'+query);page.wait_for_function(ready)
            lab=page.locator('[data-media-id=climate-lab]').first
            assert '-15.5' in lab.locator('.il-lab-result').inner_text() and '0 mm' in lab.locator('.il-lab-result').inner_text()
            assert lab.get_by_role('link',name='查看月数据来源').get_attribute('href')=='https://example.org/monthly'
            assert '2025年' in lab.inner_text() and '来源尚未自动核验' in lab.inner_text()
            calls=len(DeepFixture.calls)
            lab.get_by_role('combobox',name='观察月份').select_option('2');lab.get_by_role('combobox',name='比较月份').select_option('3')
            assert '气温差 缺测' in lab.locator('.il-lab-result').inner_text() and '降水差 缺测' in lab.locator('.il-lab-result').inner_text()
            assert len(DeepFixture.calls)==calls,'月份选择不能逐次调用模型'
            with page.expect_response(lambda response:response.url.endswith('/api/learning-agent/events') and response.request.method=='POST') as submitted:
                lab.get_by_role('button',name='请老师解释当前结果',exact=True).click()
            response=submitted.value;assert response.status==202,response.text();payload=response.request.post_data_json;wait(response.json()['id'])
            call=next(item for item in reversed(DeepFixture.calls) if isinstance(item,dict) and item.get('event',{}).get('mediaState',{}).get('climate-lab'))
            observed=call['event']['mediaState']['climate-lab']
            assert observed['temperatureC'] is None and observed['precipitationMm']==10
            assert observed['temperatureDifferenceC'] is None and observed['precipitationDifferenceMm'] is None
            assert observed['dataKind']=='course_provided_not_verified' and observed['year']==2025
            assert observed['stationName']=='协议夹具站（非实测）' and observed['sourceUrl']=='https://example.org/monthly'
            assert observed['aggregation']=='monthly_mean_temperature_and_monthly_total_precipitation'
            assert observed['scoringEligible'] is False and observed['resultSource']=='program_calculation'
            assert '缺测不能当零' in call['event']['text'] and '来源尚未自动核验' in call['event']['text']
            trace=next(item['traceRead'] for item in reversed(DeepFixture.calls) if isinstance(item,dict) and item.get('traceRead',{}).get('componentId')=='climate-lab')
            assert trace['events'] and trace['events'][0]['observation']['year']==2025
            forged=copy.deepcopy(payload);forged['requestId']='station-forged';forged['mediaState']['climate-lab']['stationName']='伪造站点'
            calls=len(DeepFixture.calls)
            try:
                api('/api/learning-agent/events',forged);raise AssertionError('服务端接受了学生替换站点')
            except HTTPError as error:assert error.code in (400,409),error.code
            assert len(DeepFixture.calls)==calls
            wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('climate-lab',{}).get('state',{}).get('month')==2)
            # 提交解释后更改为不同月份，必须从新草稿恢复，不能只恢复已提交活动。
            lab.get_by_role('combobox',name='观察月份').select_option('7');lab.get_by_role('combobox',name='比较月份').select_option('1')
            saved=wait_for_api(page,api,path,lambda data:data.get('componentDrafts',{}).get('climate-lab',{}).get('state',{})==dict(schemaVersion=1,contentVersion=1,month=7,compareMonth=1))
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
            lab=page.locator('[data-media-id=climate-lab]').first
            assert lab.get_by_role('combobox',name='观察月份').input_value()=='7' and lab.get_by_role('combobox',name='比较月份').input_value()=='1'
            assert '45.5 °C' in lab.locator('.il-lab-result').inner_text() and '2000 mm' in lab.locator('.il-lab-result').inner_text()
            assert '2025年' in lab.inner_text() and lab.get_by_role('link',name='查看月数据来源').get_attribute('href')=='https://example.org/monthly'
            assert api(path)['lesson']['evaluations']==before['lesson']['evaluations']
            lab.screenshot(path=output/'station-restarted-390.png');assert not errors,errors
            context.close();browser.close()
        finally:
            if restarted and restarted.poll() is None:restarted.terminate();restarted.wait(timeout=20)
            if log:log.close()
    report=dict(passed=True,mockAIOnly=True,realStationVerified=False,paidModelRequests=0,missingNotZero=True,
                stationMetadataPreserved=True,serverRecalculated=True,traceToolRead=True,stationForgeryRejected=True,
                unsubmittedStateRestoredAfterRestart=True,newBrowserRestored=True,formalEvaluationsUnchanged=True,pageErrors=errors,
                executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main(sys.argv[1],Path(sys.argv[2]).resolve())
