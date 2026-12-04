"""真实AIClient的本机HTTP计时；不访问外部模型，不记录提示词、凭据或模型正文。"""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import socket
import subprocess
import threading
import time


class Fixture(BaseHTTPRequestHandler):
    mode = ''
    body_bytes = 0
    requests = 0

    def log_message(self,*_):
        pass

    def do_POST(self):
        self.connection.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
        request=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        assert request['messages'][0]['content']=='private-prompt-marker'
        assert self.headers['Authorization']=='Bearer private-fixture-key'
        type(self).requests+=1
        mode=type(self).mode
        if mode=='http_error':
            body=b'{"error":{"message":"private-provider-error"}}'
        elif mode=='invalid':
            body=b'data: {"choices":[{"delta":{"content":5}}]}\n\ndata: [DONE]\n\n'
        else:
            count=20 if mode=='continuous' else 3 if mode=='slow_consumer' else 1 if mode=='eof' else 2
            frames=[]
            for index in range(count):
                frame={'choices':[{'delta':{'content':'private-response-'+str(index)},'finish_reason':'stop' if mode=='eof' else None}]}
                frames.append(('data: '+json.dumps(frame,separators=(',',':'))+('' if mode=='eof' else '\n\n')).encode())
            if mode!='eof':frames.append(b'data: [DONE]\n\n')
            body=b''.join(frames)
        type(self).body_bytes=len(body)
        self.send_response(503 if mode=='http_error' else 200)
        self.send_header('Content-Type','text/event-stream')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        try:
            if mode=='upstream_idle':
                self.wfile.write(frames[0]);self.wfile.flush();time.sleep(.5)
                self.wfile.write(b''.join(frames[1:]));self.wfile.flush()
            else:
                self.wfile.write(body);self.wfile.flush()
        except (BrokenPipeError,ConnectionResetError,ConnectionAbortedError):
            pass


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe',type=Path)
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    reports=[]
    server=ThreadingHTTPServer(('127.0.0.1',0),Fixture)
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    try:
        for mode in ('continuous','upstream_idle','slow_consumer','eof','cancel','throw','invalid','http_error'):
            Fixture.mode=mode;before=Fixture.requests
            process=subprocess.run([str(args.probe.resolve()),f'http://127.0.0.1:{server.server_port}/v1',mode],capture_output=True,text=True,encoding='utf-8',timeout=15)
            assert process.returncode==0,{'mode':mode,'exit':process.returncode}
            lines=[line for line in process.stderr.splitlines() if line.startswith('[ai-stream-cadence] ')]
            assert len(lines)==1 and Fixture.requests==before+1,{'mode':mode,'diagnosticLines':len(lines),'requests':Fixture.requests-before}
            # 对实际输出逐字检查；错误正文及回调异常原文也不能混入诊断。
            for private in ('private-prompt-marker','private-fixture-key','private-response-','private-provider-error','private-consumer-error','127.0.0.1'):
                assert private not in process.stderr
            report=json.loads(lines[0][len('[ai-stream-cadence] '):]);result=json.loads(process.stdout)
            cadence=report['cadence']
            assert report['activityId']=='cadence-probe-'+mode and len(lines[0].encode())<1800
            assert cadence['contentChunks']==result['chunks'] and cadence['contentUtf8Bytes']==result['contentUtf8Bytes']
            assert sum(cadence['receiveIdleBuckets'])==max(0,cadence['receiveBatches']-1)
            assert sum(cadence['contentGapBuckets'])==max(0,cadence['contentChunks']-1)
            assert cadence['receivedBodyBytes']<=Fixture.body_bytes
            if mode in ('continuous','upstream_idle','slow_consumer','eof'):
                assert result['outcome']=='completed' and cadence['receivedBodyBytes']==Fixture.body_bytes
            if mode=='continuous':assert result['chunks']==20
            if mode=='upstream_idle':assert cadence['maxReceiveIdleMs']>=350 and cadence['maxConsumerWorkMs']<150
            if mode=='slow_consumer':
                assert cadence['maxConsumerWorkMs']>=250 and cadence['maxReceiveWorkMs']>=cadence['maxConsumerWorkMs']
                assert cadence['maxDecodeWorkMs']<150
            if mode=='eof':assert result['chunks']==1
            if mode=='cancel':assert result['outcome']=='cancelled' and report['cancelled'] is True and result['chunks']==1
            if mode=='throw':assert result['outcome']=='consumer_error' and report['callbackFailed'] is True
            if mode=='invalid':assert result['outcome']=='invalid_response' and report['invalidFrame'] is True and cadence['firstContentMs'] is None
            if mode=='http_error':assert result['outcome']=='provider_5xx' and report['httpStatus']==503 and cadence['firstContentMs'] is None
            reports.append(dict(mode=mode,outcome=result['outcome'],diagnostic=report))
    finally:
        server.shutdown();server.server_close();thread.join(timeout=3)
    output=dict(passed=True,paidModelRequests=0,scope='真实AIClient及本机HTTP提供方；不含浏览器绘制或真实提供方',reports=reports)
    if args.output:
        with args.output.open('x',encoding='utf-8') as stream:json.dump(output,stream,ensure_ascii=False,indent=2)
    print(json.dumps(dict(passed=True,cases=len(reports),paidModelRequests=0),ensure_ascii=False))


if __name__=='__main__':main()
