"""宽窄屏、浅深色与地图操作验证；组件本地刷新不冒充课堂数据库恢复。"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright


def main(output):
    repo = Path(__file__).resolve().parents[1]
    output.mkdir(parents=True, exist_ok=False)

    class Handler(SimpleHTTPRequestHandler):
        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=str(repo / 'public')))
    Thread(target=server.serve_forever, daemon=True).start()
    views = []
    try:
        with sync_playwright() as runner:
            browser = runner.chromium.launch(headless=True, channel='msedge')
            for width in (1280, 390):
                page = browser.new_page(viewport=dict(width=width, height=1000))
                errors = []
                page.on('pageerror', lambda error, errors=errors: errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/interactive-labs.html')
                page.get_by_role('button', name='地理 · 地图与经纬度', exact=True).click()
                lab = page.locator('[data-lab-type=map_lab]')
                result = lab.locator('.il-lab-result')
                assert '10,007.543' in result.inner_text()
                lat = lab.get_by_role('spinbutton', name='探针纬度（−90至90°）', exact=True)
                lon = lab.get_by_role('spinbutton', name='探针经度（−180至180°）', exact=True)
                lat.fill('90')
                assert '探针到A约 10,007.543' in result.inner_text()
                lat.fill('91')
                assert '纬度90°' in lab.inner_text() and '范围内' in lab.get_by_role('status').inner_text()
                lat.fill('')
                assert '请填写' in lab.get_by_role('status').inner_text()
                lat.fill('0')
                lon.fill('-179')
                lat.focus()
                lat.press('ArrowUp')
                assert lat.input_value() == '1'
                assert page.evaluate('document.activeElement.getAttribute("aria-label")') == '探针纬度（−90至90°）'
                lab.get_by_role('combobox', name='地点A', exact=True).select_option('b')
                page.reload()
                page.get_by_role('button', name='地理 · 地图与经纬度', exact=True).click()
                assert lat.input_value() == '1' and lon.input_value() == '-179'
                assert lab.get_by_role('combobox', name='地点A', exact=True).input_value() == 'b'
                assert '已恢复' in lab.get_by_role('status').inner_text()
                lab.get_by_role('button', name='重置探索', exact=True).click()
                assert lat.input_value() == '0' and lon.input_value() == '0'
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                themes = []
                for theme in ('light', 'dark'):
                    page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme', theme)
                    contrast = lab.evaluate(r"""lab=>{
                      const rgb=v=>v.match(/[\d.]+/g).slice(0,3).map(Number);
                      const lum=v=>rgb(v).map(n=>{n/=255;return n<=.04045?n/12.92:((n+.055)/1.055)**2.4;}).reduce((s,n,i)=>s+n*[.2126,.7152,.0722][i],0);
                      const ratio=(a,b)=>{a=lum(a);b=lum(b);return (Math.max(a,b)+.05)/(Math.min(a,b)+.05);};
                      const map=lab.querySelector('svg'),bg=getComputedStyle(map).backgroundColor;
                      return {note:ratio(getComputedStyle(lab.querySelector('.il-note')).color,getComputedStyle(lab.closest('.labs-workspace')).backgroundColor),
                        coast:ratio(getComputedStyle(map.querySelector('path')).stroke,bg),
                        marker:ratio(getComputedStyle(map.querySelector('circle')).stroke,bg)};
                    }""")
                    assert contrast['note'] >= 4.5 and contrast['coast'] >= 3 and contrast['marker'] >= 3, (theme, contrast)
                    themes.append(dict(theme=theme, contrast=contrast))
                    lab.screenshot(path=output / f'map-{theme}-{width}.png')
                extra = page.evaluate("""()=>{
                  const host=document.createElement('div');document.body.append(host);window.mapCallbacks=0;
                  const config={type:'map_lab',datasetId:'course_locations',points:[
                    {id:'a',label:'<img src=x onerror=alert(1)>',latitude:0,longitude:179,sourceUrl:'https://example.org/a',timeLabel:'材料时期'},
                    {id:'b',label:'课程点B',latitude:0,longitude:-179,sourceUrl:'https://example.org/b'}]};
                  const mounted=GangyiInteractiveLabs.mount(host,config,{contentVersion:1,onChange(){mapCallbacks++}});
                  const safe=!host.querySelector('img')&&host.textContent.includes('<img src=x')&&host.textContent.includes('材料时期');
                  const shortArc=host.querySelector('.il-lab-result').textContent.includes('222.38985');
                  const source=host.querySelector('a[href="https://example.org/a"]')?.rel==='noopener noreferrer';
                  const input=host.querySelector('input');mounted.destroy();input.value='2';input.dispatchEvent(new Event('input'));
                  host.remove();return {safe,shortArc,source,unmountedCallbacks:mapCallbacks};
                }""")
                assert extra['safe'] and extra['shortArc'] and extra['source'] and extra['unmountedCallbacks'] == 0, extra
                assert not errors, errors
                views.append(dict(width=width, keyboardFocus=True, invalidInputPreservesState=True,
                    localRefreshRestored=True, reset=True, themes=themes, extra=extra, pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    report = dict(componentBrowserPassed=True, views=views, paidModelRequests=0,
        classroomDatabaseRestartVerified=False, realModelTeachingEvaluated=False)
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
