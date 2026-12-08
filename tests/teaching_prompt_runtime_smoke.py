"""由真实服务发请求，核对编译规则进入对应阶段；仅使用本机协议模型。"""
from hashlib import sha256
import io
import json
from pathlib import Path
import sys
import time
import classroom_v560_fixture as fixture
from deep_course_integration_smoke import DeepFixture

class PromptAuditFixture(DeepFixture):
    audits=[]
    def do_POST(self):
        raw=self.rfile.read(int(self.headers['Content-Length']));request=json.loads(raw)
        context={}
        for message in request.get('messages',[]):
            try:
                value=json.loads(message.get('content',''))
                if isinstance(value,dict) and 'event' in value:context=value;break
            except (ValueError,TypeError):pass
        # 主控按阶段插入独立system消息，不能只检查第一条基础规则。
        system='\n'.join(message.get('content','') for message in request['messages'] if message.get('role')=='system')
        type(self).audits.append(dict(eventType=context.get('event',{}).get('type'),
            generatorRule='只生成本轮set_deep_content工具能力目录' in system,
            selectionRule='mode:selection' in system,
            reviewTimingRule='晚批改或晚确认不能把早先提交变成延迟作答' in system,
            systemSha256=sha256(system.encode('utf-8')).hexdigest()))
        self.rfile=io.BytesIO(raw);super().do_POST()

def main(executable,output):
    output.mkdir(parents=True,exist_ok=False);fixture.FixtureAI=PromptAuditFixture
    with fixture.start_session(executable) as (info,api,_):
        def wait(task):
            deadline=time.monotonic()+90
            while time.monotonic()<deadline:
                result=api('/api/learning-agent?taskId='+task)
                if result['status'] not in ('pending','running'):
                    assert result['status'] in ('ready','waiting_student'),result.get('error');return result
                time.sleep(.08)
            raise TimeoutError(task)
        course=wait(api('/api/generate-plan',dict(goal='提示正文阶段核对',mode='deep',requestId='prompt-plan'))['id'])['course']['id']
        lesson=wait(api('/api/deep-course/start',dict(courseId=course,phaseIndex=1,topicIndex=1,requestId='prompt-start'))['task']['id'])['lesson']['id']
        assert any(a['eventType']=='prepare_next' and a['generatorRule'] and a['selectionRule'] for a in PromptAuditFixture.audits),PromptAuditFixture.audits
        task=api('/api/learning-agent/events',dict(type='lesson_finish_request',courseId=course,lessonId=lesson,
                    text='请只根据已有发布评价判断本节进展，不因读完或说懂了认定掌握。',requestId='prompt-finish'))['id']
        wait(task)
        assert any(a['eventType']=='lesson_finish_request' and a['reviewTimingRule'] for a in PromptAuditFixture.audits),PromptAuditFixture.audits
    report=dict(passed=True,mockAIOnly=True,paidModelRequests=0,scope='实际服务发出的系统提示，不评价模型是否遵循或真实教学质量',
                audits=PromptAuditFixture.audits,runtimeDirectory=info['runtimeDirectory'],executableSha256=sha256(Path(executable).read_bytes()).hexdigest())
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main(sys.argv[1],Path(sys.argv[2]).resolve())
