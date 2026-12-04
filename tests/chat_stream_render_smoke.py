"""验证实际导师和简明课堂的增量显示、阅读位置及终态；只用本机模拟模型。"""
import io
import json
from pathlib import Path
import sys
from threading import Event
import time
from urllib.parse import urlencode

from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture


class SmoothFixture(fixture.FixtureAI):
    resume = Event()
    finish_gate = Event()
    prefix = '连续显示验收：首段已经到达。\n\n'
    body = prefix + ''.join(f'第{i}段：**观察变化**，说明 $x+1$ 的含义，保留你的推理。\n\n' for i in range(180)) + '末片已到，等待结束。'

    def do_POST(self):
        raw = self.rfile.read(int(self.headers['Content-Length']))
        request = json.loads(raw)
        if not any('连续显示验收' in str(item.get('content', '')) for item in request.get('messages', [])):
            self.rfile = io.BytesIO(raw)
            return super().do_POST()
        self.send_response(200)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()

        def emit(text):
            chunk = {'choices': [{'delta': {'content': text}, 'finish_reason': None}]}
            self.wfile.write(('data: ' + json.dumps(chunk, ensure_ascii=False) + '\n\n').encode())
            self.wfile.flush()

        response = json.dumps(dict(teaching=dict(helpType='explanation'), message=self.body,
                                   actions=[], state='waiting_student'), ensure_ascii=False)
        split = response.index(self.prefix.splitlines()[0]) + len(self.prefix.splitlines()[0])
        emit(response[:split])
        if not self.resume.wait(25):
            raise TimeoutError('未在模型结束前显示首段')
        # 每次仅送入新分片，不通过浏览器伪造已收到的模型正文。
        for index in range(split, len(response), 55):
            emit(response[index:index + 55])
            time.sleep(.01)
        if not self.finish_gate.wait(25):
            raise TimeoutError('未在结束帧前检查尾片')
        self.wfile.write(b'data: [DONE]\n\n')
        self.wfile.flush()


def main():
    executable, output = sys.argv[1:3]
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=False)
    fixture.FixtureAI = SmoothFixture
    report = {'paidModelRequests': 0, 'scope': '实际服务与两处产品页面；本机模拟分片，不代表真实提供方输出速度'}
    with fixture.start_session(executable) as (info, _, _), sync_playwright() as runner:
        browser = runner.chromium.launch(headless=True, channel='msedge')
        page = browser.new_page(viewport={'width': 1280, 'height': 900})
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        for kind in ('tutor', 'classroom'):
            SmoothFixture.resume.clear()
            SmoothFixture.finish_gate.clear()
            if kind == 'tutor':
                page.goto(info['base'] + '/ask')
                input_selector, submit_selector = '#ask-question', '#ask-submit'
                body_selector, scroll_selector = '.chat-row-ai .chat-body', '#ask-messages'
            else:
                page.goto(info['base'] + '/learn?' + urlencode({'lessonId': info['lessonId']}))
                input_selector, submit_selector = '#lesson-input', '#lesson-send'
                body_selector, scroll_selector = '#lesson-sections .chat-message.assistant .chat-message-body', '#lesson-scroll'
            page.locator(input_selector).fill('连续显示验收 ' + kind)
            page.locator(submit_selector).click()
            body = page.locator(body_selector).filter(has_text=SmoothFixture.prefix.splitlines()[0]).last
            body.wait_for()
            page.locator(input_selector).fill('保持未提交草稿')
            body.evaluate("node=>{window.streamNode=node;window.originalText=node.firstChild;const range=document.createRange();range.setStart(originalText,0);range.setEnd(originalText,6);getSelection().removeAllRanges();getSelection().addRange(range);window.selectedText=getSelection().toString()}")
            # 明确触发用户上翻，不让后续输出抢走阅读位置。
            page.evaluate("selector=>{const box=document.querySelector(selector);window.readingBox=box;box.scrollTop=0;box.dispatchEvent(new Event('scroll'))}", scroll_selector)
            SmoothFixture.resume.set()
            page.wait_for_function("window.streamNode.textContent.includes('末片已到，等待结束。')", timeout=25000)
            observed = page.evaluate("""()=>({sameTextNode:streamNode.firstChild===originalText,
                oneTextNode:streamNode.childNodes.length===1 && streamNode.firstChild.nodeType===3,
                exactText:streamNode.textContent,selectedTextRetained:getSelection().toString()===selectedText,
                whiteSpace:getComputedStyle(streamNode).whiteSpace})""")
            assert observed['sameTextNode'] and observed['oneTextNode'] and observed['selectedTextRetained'], observed
            assert observed['exactText'] == SmoothFixture.body
            assert observed['whiteSpace'] == 'pre-wrap'
            # 上翻发生在已形成溢出之后，再送入组件级新片，检查滚动策略。
            if kind == 'tutor':
                body.evaluate("node=>{const box=node.closest('#ask-messages')||document.scrollingElement;box.scrollTop=0;box.dispatchEvent(new Event('scroll'))}")
            assert page.locator(input_selector).input_value() == '保持未提交草稿'
            page.screenshot(path=str(output / (kind + '-streaming.png')))
            SmoothFixture.finish_gate.set()
            page.wait_for_function("selector=>!document.querySelector(selector).disabled", arg=submit_selector, timeout=25000)
            page.locator(body_selector).filter(has_text='末片已到，等待结束。').last.locator('.katex').first.wait_for()
            observed.pop('exactText')
            report[kind] = observed

        # 在同一真实页面上验证完成前报错、迟到分片、改写及阅读位置。
        report['terminalAndReading'] = page.evaluate("""async()=>{
          const host=document.createElement('div');host.style.cssText='height:200px;overflow:auto;width:700px';document.body.append(host);
          const view=GangyiChat.createAssistantView(host,{scrollRoot:host});
          view.push('**首段**\\n'.repeat(100));await new Promise(requestAnimationFrame);
          host.scrollTop=0;host.dispatchEvent(new Event('scroll'));
          view.push('尾片');await new Promise(requestAnimationFrame);
          const readingStayed=host.scrollTop===0, jumpVisible=!host.querySelector('.chat-jump-wrap').hidden;
          view.push('未绘制的最后一片');view.fail('模拟断线');view.push('不应混入的迟到片');
          await new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)));
          const failure=host.textContent;
          const failRetained=failure.includes('未绘制的最后一片')&&failure.includes('模拟断线')&&!failure.includes('不应混入');
          const second=GangyiChat.createAssistantView(host,{scrollRoot:host});let completed=0;
          second.push('<img src=x onerror=alert(1)> $x+1$');second.complete(()=>completed++);second.complete(()=>completed++);
          await new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)));
          const finalizedOnce=completed===1&&!second.bubble.querySelector('img')&&!!second.bubble.querySelector('.katex');
          const target=document.createElement('div');host.append(target);GangyiChat.paintStreamText(target,'旧草稿很长');const textNode=target.firstChild;
          GangyiChat.paintStreamText(target,'新稿');const replacementExact=target.textContent==='新稿'&&target.firstChild===textNode;
          host.remove();return {readingStayed,jumpVisible,failRetained,finalizedOnce,replacementExact};
        }""")
        assert all(report['terminalAndReading'].values()), report['terminalAndReading']
        assert not errors, errors
        page.set_viewport_size({'width': 390, 'height': 844})
        assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
        page.screenshot(path=str(output / 'classroom-completed-mobile.png'))
        report.update(passed=True, pageErrors=errors)
        browser.close()
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main()
