"""实际浏览器验证生态组件参数、恢复和卸载；自编参数不是实测或教学质量验收。"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright

def main(output):
    repo=Path(__file__).resolve().parents[1]; output.mkdir(parents=True,exist_ok=True)
    class Handler(SimpleHTTPRequestHandler):
        def log_message(self,*_): pass
    server=ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=str(repo/'public')))
    Thread(target=server.serve_forever,daemon=True).start();results=[]
    try:
        with sync_playwright() as driver:
            browser=driver.chromium.launch(channel='msedge',headless=True)
            for width in (1280,390):
                page=browser.new_page(viewport=dict(width=width,height=950));errors=[]
                page.on('pageerror',lambda error:errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/interactive-labs.html')
                page.get_by_role('button',name='生物 · 生态能量',exact=True).click()
                lab=page.locator('[data-lab-type=ecology_lab]')
                assert '200' in lab.locator('.il-lab-result').inner_text()
                control=lab.get_by_role('spinbutton',name='生产者至初级消费者效率（%）',exact=True)
                control.fill('20');assert '400' in lab.locator('.il-lab-result').inner_text()
                control.focus();control.press('ArrowUp');assert control.input_value()=='21'
                assert '420' in lab.locator('.il-lab-result').inner_text()
                control.fill('101');assert '请输入' in lab.get_by_role('status').inner_text()
                assert '420' in lab.locator('.il-lab-result').inner_text()
                control.fill('20');page.reload();page.get_by_role('button',name='生物 · 生态能量',exact=True).click()
                assert lab.get_by_role('spinbutton',name='生产者至初级消费者效率（%）',exact=True).input_value()=='20'
                lab.get_by_role('spinbutton',name='生产者净生产能量',exact=True).fill('0')
                assert '为 0 ' in lab.locator('.il-lab-result').inner_text()
                assert lab.locator('svg rect[width="0"]').count()==3
                lab.get_by_role('button',name='重置探索',exact=True).click()
                assert '200' in lab.locator('.il-lab-result').inner_text()
                assert '10%不是固定定律' in lab.inner_text() and '不是实测' in lab.inner_text()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
                lab.screenshot(path=output/f'ecology-{width}.png')
                page.evaluate('''()=>{const host=document.createElement('div');document.body.append(host);window.callbacks=0;
                  const lab=GangyiInteractiveLabs.mount(host,{type:'ecology_lab'},{contentVersion:1,onChange(){callbacks++;}});
                  const field=host.querySelector('input');lab.destroy();field.value='123';field.dispatchEvent(new Event('input'));host.remove();}''')
                assert page.evaluate('callbacks')==0;assert not errors,errors
                results.append(dict(width=width,parameters=True,invalidInputPreservesState=True,keyboard=True,refreshRestored=True,zeroEnergy=True,reset=True,unmountedStopsCallbacks=True,pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown();server.server_close()
    report=dict(protocolOnly=True,realModelTeachingEvaluated=False,paidModelRequests=0,views=results)
    (output/'browser-results.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__': main(Path(sys.argv[1]).resolve())
