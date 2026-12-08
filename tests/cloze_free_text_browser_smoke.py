"""宽窄屏实际浏览器：填写原字、输入法、错误阻止、焦点与清理；不冒充数据库恢复。"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright


def main(output):
    output.mkdir(parents=True,exist_ok=False)
    root=Path(__file__).resolve().parents[1]
    class Handler(SimpleHTTPRequestHandler):
        def log_message(self,*_):pass
    server=ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=str(root/'public')))
    thread=Thread(target=server.serve_forever,daemon=True);thread.start();reports=[]
    try:
        with sync_playwright() as runner:
            browser=runner.chromium.launch(headless=True,channel='msedge')
            try:
                for width in (1280,390):
                    page=browser.new_page(viewport=dict(width=width,height=1000));errors=[]
                    page.on('pageerror',lambda error,errors=errors:errors.append(str(error)))
                    page.goto(f'http://127.0.0.1:{server.server_port}/interactive-labs.html')
                    page.get_by_role('button',name='英语 · 自由填写',exact=True).click()
                    lab=page.locator('[data-cloze-mode=free_text]')
                    first=lab.get_by_role('textbox',name='第1空',exact=True);second=lab.get_by_role('textbox',name='第2空',exact=True)
                    first.fill(' Has been ')
                    first.evaluate('(field)=>{window.originalFreeField=field;field.setSelectionRange(4,4)}')
                    page.keyboard.insert_text('X')
                    assert first.evaluate('field=>field===window.originalFreeField&&field===document.activeElement&&field.selectionStart===5')
                    assert first.input_value()==' HasX been '
                    first.fill(' Because ')
                    lab.get_by_role('textbox',name='解释第1空的填写（可不填）').fill('原始理由 🌱')
                    second.fill(' then')
                    read=lambda:json.loads(page.evaluate("localStorage.getItem('gangyi-lab-demo:cloze_free')"))
                    assert read()['choices']==[' Because ',' then'] and read()['reasons'][0]=='原始理由 🌱'
                    first.fill('a'*121)
                    assert first.get_attribute('aria-invalid')=='true' and read()['choices'][0]==' Because '
                    second.focus();assert first.input_value()=='a'*121
                    assert '超出范围' in lab.get_by_role('status').inner_text() or '暂未应用' in lab.get_by_role('status').inner_text()
                    first.fill('<img src=x onerror=alert(1)>')
                    lab.locator('details').locator('summary').click()
                    assert lab.locator('details p').inner_text().find('<img src=x onerror=alert(1)>')>=0 and lab.locator('img').count()==0
                    first.fill(' \u3000\u00a0');second.fill('')
                    assert '已填写 0/2' in lab.locator('.il-lab-result').inner_text() and read()['choices']==[' \u3000\u00a0',None]
                    first.fill('before')
                    first.evaluate("field=>field.dispatchEvent(new CompositionEvent('compositionstart',{bubbles:true}))")
                    first.fill('组合输入')
                    assert read()['choices'][0]=='before'
                    first.evaluate("field=>field.dispatchEvent(new CompositionEvent('compositionend',{bubbles:true}))")
                    assert read()['choices'][0]=='组合输入'
                    first.fill(' Because ');second.fill(' then')
                    page.reload();page.get_by_role('button',name='英语 · 自由填写',exact=True).click()
                    assert first.input_value()==' Because ' and second.input_value()==' then'
                    first.focus();assert lab.get_by_role('textbox',name='解释第1空的填写（可不填）').input_value()=='原始理由 🌱'
                    for theme in ('light','dark'):
                        page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme',theme)
                        assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                        contrast=lab.evaluate(r'''lab=>{
                          const lum=v=>v.match(/[\d.]+/g).slice(0,3).map(Number).map(n=>{n/=255;return n<=.04045?n/12.92:((n+.055)/1.055)**2.4}).reduce((s,n,i)=>s+n*[.2126,.7152,.0722][i],0);
                          const ratio=(a,b)=>(Math.max(lum(a),lum(b))+.05)/(Math.min(lum(a),lum(b))+.05);
                          const field=lab.querySelector('.il-cloze-gap input'),style=getComputedStyle(field);
                          return {input:ratio(style.color,style.backgroundColor),placeholder:ratio(getComputedStyle(field,'::placeholder').color,style.backgroundColor),note:ratio(getComputedStyle(lab.querySelector('.il-note')).color,getComputedStyle(lab.closest('.labs-workspace')).backgroundColor)};
                        }''')
                        assert all(value>=4.5 for value in contrast.values()),(theme,contrast)
                        first.focus();assert first.evaluate("field=>getComputedStyle(field).outlineStyle!=='none'")
                        lab.screenshot(path=output/f'free-{theme}-{width}.png');reports.append(dict(width=width,theme=theme,contrast=contrast))
                    lifecycle=page.evaluate('''()=>{
                      const host=document.createElement('div');document.body.append(host);let changes=0,explained=0;
                      const instance=GangyiInteractiveCloze.mount(host,{type:'cloze_lab',mode:'free_text',datasetId:'course_cloze',sourceLabel:'自编20空协议材料',fragments:['a',...Array(20).fill(' b')]},{contentVersion:1,onChange(){changes++},onExplain(){explained++}});
                      const fields=host.querySelectorAll('.il-cloze-gap input'),last=fields[19],button=[...host.querySelectorAll('button')].find(b=>b.textContent==='请老师讨论当前填写');
                      last.value='has been';last.dispatchEvent(new Event('input',{bubbles:true}));
                      const saved=instance.getState().choices[19];last.value='x'.repeat(121);last.dispatchEvent(new Event('input',{bubbles:true}));
                      let refused=false;try{instance.getState()}catch(_){refused=true}
                      button.click();const disabled=button.disabled;last.value='works';last.dispatchEvent(new Event('input',{bubbles:true}));
                      const corrected=instance.getState().choices[19],enabled=!button.disabled;
                      instance.destroy();const before=changes;last.value='after-destroy';last.dispatchEvent(new Event('input',{bubbles:true}));host.remove();
                      return {count:fields.length,saved,refused,disabled,explained,corrected,enabled,noLateEvent:changes===before};
                    }''')
                    assert lifecycle==dict(count=20,saved='has been',refused=True,disabled=True,explained=0,corrected='works',enabled=True,noLateEvent=True),lifecycle
                    assert not errors,errors;page.close()
            finally:browser.close()
    finally:server.shutdown();server.server_close();thread.join(timeout=3)
    (output/'report.json').write_text(json.dumps(dict(passed=True,paidModelRequests=0,scope='静态页面和隔离演示本地恢复；课堂数据库恢复另测',reports=reports),ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,viewportThemes=len(reports),paidModelRequests=0)))


if __name__=='__main__':main(Path(sys.argv[1]).resolve())
