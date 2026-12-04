/* 展示记录的慢回执、连续更新、提交屏障和失败重试不得影响流式投递或丢失阅读证据。 */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const test = require('node:test');
const source = fs.readFileSync(path.join(__dirname, '../public/learning-agent.js'), 'utf8');
const drain = () => new Promise(resolve => setImmediate(resolve));

function fixture() {
  let now = 0, nextTimer = 0;
  const timers = new Map(), requests = [], sockets = [], listeners = {};
  const window = {addEventListener(name, callback) { listeners[name] = callback; }};
  class Socket {
    constructor() { this.listeners = {}; sockets.push(this); }
    addEventListener(name, callback) { this.listeners[name] = callback; }
    send() {}
    close() { this.closed = true; }
    event(value) { this.listeners.message({data:JSON.stringify(value)}); }
  }
  vm.runInNewContext(source, {window, Blob, navigator:{sendBeacon:(url, data) => {requests.push({url, data, beacon:true}); return true;}},
    fetch(url, options) {
      let resolve, reject;
      const promise = new Promise((yes, no) => { resolve = yes; reject = no; });
      requests.push({url, body:options?.body && JSON.parse(options.body), reject,
        reply(value={ok:true}, status=200) { resolve({ok:status===200, status, json:async()=>value}); }});
      return promise;
    }, WebSocket:Socket, AbortController, location:{protocol:'http:',host:'fixture.invalid'},
    setTimeout(callback, delay=0) {const id=++nextTimer; timers.set(id, {callback, at:now+delay}); return id;},
    clearTimeout(id) {timers.delete(id);}
  });
  async function advance(milliseconds) {
    const until = now + milliseconds;
    while (true) {
      const next = [...timers].filter(([,timer])=>timer.at<=until).sort((a,b)=>a[1].at-b[1].at)[0];
      if (!next) break;
      const [id,timer] = next; timers.delete(id); now=timer.at; timer.callback(); await drain();
    }
    now = until; await drain();
  }
  return {api:window.GangyiAgent, requests, sockets, advance, listeners};
}

test('持续状态更新立即投递正文，后台记录按固定窗口保存且慢回执不会重发', async () => {
  const f=fixture(); let text='';
  f.api.watch('task', {onEvent(event) {if(event.type==='delta')text+=event.text; return true;}});
  f.requests[0].reply({status:'running',events:[]}); await drain();
  const socket=f.sockets[0]; socket.listeners.open();
  for (let seq=1;seq<=60;seq++) {
    const event={seq,type:'delta',field:'message',text:String(seq)+'。'};
    socket.event(event); socket.event({type:'state',task:{status:'running',events:[event]}});
    await f.advance(10);
    assert.ok(text.endsWith(String(seq)+'。'), '保存回执未到也必须立即投递新文字');
  }
  const writes=f.requests.filter(row=>row.url==='/api/learn/exposure');
  assert.equal(writes.length,1, '400毫秒开始首批，回执未到期间不能再启动重复请求');
  assert.equal(writes[0].body.seq,40, '持续输出不应不断重置保存窗口');
  writes[0].reply(); await drain(); await f.advance(400);
  const next=f.requests.filter(row=>row.url==='/api/learn/exposure')[1];
  assert.equal(next.body.seq,60, '旧回执不能清掉随后到达的展示记录');
  assert.deepEqual(next.body.displayedSequences, Array.from({length:60},(_,i)=>i+1));
  next.reply(); await drain();
  await f.api.flushExposure();
  assert.equal(f.requests.filter(row=>row.url==='/api/learn/exposure').length,2);
});

test('提交先等待旧回执，再保存新增完整阅读记录，成功后才发送作答', async () => {
  const f=fixture();
  f.api.recordMessages('task',1,[1],false); await f.advance(400);
  f.api.recordMessages('task',2,[1,2],true);
  const submit=f.api.submit({type:'question_answer',text:'实际回答'});
  await drain(); assert.equal(f.requests.length,1);
  f.requests[0].reply(); await drain();
  assert.equal(f.requests.length,2);
  assert.deepEqual(f.requests[1].body.completeSequences,[1,2]);
  assert.equal(f.requests[1].body.seq,2);
  assert.ok(!f.requests.some(row=>row.url==='/api/learning-agent/events'));
  f.requests[1].reply(); await drain();
  assert.equal(f.requests[2].url,'/api/learning-agent/events');
  f.requests[2].reply({id:'answer-task'}); assert.equal((await submit).id,'answer-task');
});

test('并发手动保存共用请求；失败保留队列且阻止越过提交屏障', async () => {
  const f=fixture(); f.api.recordMessages('task',1,[1],true);
  const first=f.api.flushExposure(), second=f.api.flushExposure();
  const observed=Promise.allSettled([first,second]); await drain();
  assert.equal(f.requests.length,1);
  f.requests[0].reply({error:'临时保存失败'},503);
  const results=await observed; assert.ok(results.every(row=>row.status==='rejected'));
  const submit=f.api.submit({type:'question_answer'}); const failed=assert.rejects(submit,/临时保存失败/);
  await drain(); f.requests[1].reply({error:'临时保存失败'},503); await failed;
  assert.ok(!f.requests.some(row=>row.url==='/api/learning-agent/events'));
  const retry=f.api.flushExposure(); await drain();
  assert.deepEqual(f.requests[2].body.completeSequences,[1]); f.requests[2].reply(); await retry;
});

test('同批有失败和迟到回执时等所有请求结束；新版板块不被旧回执删除', async () => {
  const f=fixture();
  f.api.recordSections('lesson-a',[{id:'section-a',version:1,complete:true}]);
  f.api.recordSections('lesson-b',[{id:'section-b',version:1,complete:false}]);
  const first=f.api.flushExposure(); const rejected=assert.rejects(first,/保存失败/); await drain();
  f.requests[0].reply({error:'保存失败'},503); await drain();
  f.api.recordSections('lesson-b',[{id:'section-b',version:2,complete:true}]);
  await f.advance(800); assert.equal(f.requests.length,2, '失败不能提前释放另一个尚未完成的请求');
  f.requests[1].reply(); await rejected;
  const retry=f.api.flushExposure(); await drain();
  assert.equal(f.requests.length,4);
  assert.equal(f.requests[3].body.sections[0].version,2);
  assert.equal(f.requests[3].body.sections[0].complete,true);
  f.requests[2].reply(); f.requests[3].reply(); await retry;
});

test('离开页面时未确认的最新序号和完整阅读范围仍进入发送队列', async () => {
  const f=fixture(); f.api.recordMessages('task',8,[7,8],true);
  f.listeners.pagehide(); assert.equal(f.requests.length,1); assert.equal(f.requests[0].beacon,true);
  const body=JSON.parse(await f.requests[0].data.text());
  assert.equal(body.seq,8); assert.deepEqual(body.displayedSequences,[7,8]); assert.deepEqual(body.completeSequences,[7,8]);
});
