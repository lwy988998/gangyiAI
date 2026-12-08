"""组件宽窄屏与主题交互；不调用模型，不将本地刷新当作课堂数据库恢复。"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright

def main(output):
    repo=Path(__file__).resolve().parents[1];output.mkdir(parents=True,exist_ok=False)
    class Handler(SimpleHTTPRequestHandler):
        def log_message(self,*_):pass
    server=ThreadingHTTPServer(('127.0.0.1',0),partial(Handler,directory=str(repo/'public')))
    Thread(target=server.serve_forever,daemon=True).start();views=[]
    try:
        with sync_playwright() as runner:
            browser=runner.chromium.launch(headless=True,channel='msedge')
            for width in (1280,390):
                page=browser.new_page(viewport=dict(width=width,height=1000));errors=[]
                page.on('pageerror',lambda error,errors=errors:errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/interactive-labs.html')
                page.get_by_role('button',name='分子电子式',exact=True).click();lab=page.locator('[data-lab-type=lewis_lab]')
                result=lab.locator('.il-lab-result');assert '当前分配 8 个' in result.inner_text()
                bond=lab.get_by_role('spinbutton',name='原子1 O—原子2 H共享电子对',exact=True)
                lone=lab.get_by_role('spinbutton',name='原子1 O孤电子对',exact=True)
                bond.fill('2');assert '多分配 2 个' in result.inner_text();assert lab.locator('svg line').count()==3
                lab.get_by_role('combobox',name='当前原子',exact=True).select_option('1')
                assert '形式电荷 = 1 − 0 − 2 = -1' in lab.inner_text()
                assert '原子2 H，孤电子对0，周围电子4，形式电荷-1' in lab.locator('svg').get_attribute('aria-label')
                lone.fill('1');assert '电子总数相符' in result.inner_text() and '至少一个原子未满足' in result.inner_text()
                previous=result.inner_text();lone.fill('');assert result.inner_text()==previous and '请填写' in lab.get_by_role('status').inner_text()
                lone.fill('0.5');assert result.inner_text()==previous and '整数' in lab.get_by_role('status').inner_text()
                lone.fill('1');bond.fill('1');lone.focus();lone.press('ArrowUp');assert lone.input_value()=='2'
                assert page.evaluate('document.activeElement.getAttribute("aria-label")')=='原子1 O孤电子对'
                assert '当前分配 8 个' in result.inner_text()
                lone.fill('1');page.reload();page.get_by_role('button',name='分子电子式',exact=True).click()
                assert lone.input_value()=='1' and '当前分配 6 个' in result.inner_text()
                assert '已恢复' in lab.get_by_role('status').inner_text()
                lab.get_by_role('button',name='重置探索',exact=True).click();assert lone.input_value()=='2'
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                contrasts=[]
                for theme in ('light','dark'):
                    page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme',theme)
                    contrast=lab.evaluate('''lab=>{
                      const rgb=v=>v.match(/[\\d.]+/g).slice(0,3).map(Number);
                      const lum=v=>rgb(v).map(n=>{n/=255;return n<=.04045?n/12.92:((n+.055)/1.055)**2.4;}).reduce((s,n,i)=>s+n*[.2126,.7152,.0722][i],0);
                      const ratio=(a,b)=>{a=lum(a);b=lum(b);return (Math.max(a,b)+.05)/(Math.min(a,b)+.05);};
                      const bg=getComputedStyle(lab.closest('.labs-workspace')).backgroundColor;
                      return {note:ratio(getComputedStyle(lab.querySelector('.il-note')).color,bg),
                        atom:ratio(getComputedStyle(lab.querySelector('svg text')).fill,getComputedStyle(lab.querySelector('svg circle')).fill),
                        bond:ratio(getComputedStyle(lab.querySelector('svg line')).stroke,bg)};
                    }''')
                    assert contrast['note']>=4.5 and contrast['atom']>=4.5 and contrast['bond']>=3,(theme,contrast)
                    contrasts.append(dict(theme=theme,contrast=contrast));lab.screenshot(path=output/f'lewis-{theme}-{width}.png')
                geometry=page.evaluate('''()=>{
                  const checks=[];
                  for(const molecule of GangyiLewisMolecules.molecules){
                    const host=document.createElement('div');document.body.append(host);
                    const lab=GangyiInteractiveLabs.mount(host,{type:'lewis_lab',moleculeId:molecule.id},{contentVersion:1});
                    const lines=[...host.querySelectorAll('svg line')],dots=[...host.querySelectorAll('svg circle[r="2.5"]')];
                    let nearest=Infinity;
                    for(const dot of dots)for(const line of lines){
                      const x=Number(dot.getAttribute('cx')),y=Number(dot.getAttribute('cy'));
                      const ax=Number(line.getAttribute('x1')),ay=Number(line.getAttribute('y1')),bx=Number(line.getAttribute('x2')),by=Number(line.getAttribute('y2'));
                      const dx=bx-ax,dy=by-ay,t=Math.max(0,Math.min(1,((x-ax)*dx+(y-ay)*dy)/(dx*dx+dy*dy)));
                      nearest=Math.min(nearest,Math.hypot(x-ax-t*dx,y-ay-t*dy));
                    }
                    checks.push({moleculeId:molecule.id,minimumDotToBondDistance:Number.isFinite(nearest)?nearest:null});
                    lab.destroy();host.remove();
                  }
                  return checks;
                }''')
                assert all(item['minimumDotToBondDistance'] is None or item['minimumDotToBondDistance']>5 for item in geometry),geometry
                page.evaluate('''()=>{const host=document.createElement('div');document.body.append(host);window.lewisCallbacks=0;
                  const lab=GangyiInteractiveLabs.mount(host,{type:'lewis_lab'},{contentVersion:1,onChange(){lewisCallbacks++;}});
                  const field=host.querySelector('input');lab.destroy();field.value='2';field.dispatchEvent(new Event('input'));host.remove();}''')
                assert page.evaluate('lewisCallbacks')==0 and not errors,errors
                views.append(dict(width=width,parameters=True,electronBudgetAndShellSeparate=True,keyboardFocus=True,
                                  invalidInputPreservesState=True,localRefreshRestored=True,reset=True,unmount=True,themes=contrasts,lonePairsAvoidBonds=geometry,pageErrors=errors));page.close()
            browser.close()
    finally:server.shutdown();server.server_close()
    report=dict(componentBrowserPassed=True,views=views,paidModelRequests=0,classroomDatabaseRestartVerified=False,realModelTeachingEvaluated=False)
    (output/'report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main(Path(sys.argv[1]).resolve())
