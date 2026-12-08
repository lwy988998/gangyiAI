"""循环流程与比较的宽窄屏/主题交互；不把组件本地刷新当作课堂数据库恢复。"""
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
                page.get_by_role('button', name='生物 · 血液循环', exact=True).click()
                lab = page.locator('[data-lab-type=circulation_lab]')
                result = lab.locator('.il-lab-result')
                previous = lab.get_by_role('button', name='上一步', exact=True)
                next_step = lab.get_by_role('button', name='下一步', exact=True)
                assert previous.is_disabled() and '右心房' in result.inner_text()
                assert lab.locator('[aria-current=step]').get_attribute('data-circulation-node') == 'right_atrium'
                next_step.click()
                next_step.focus()
                next_step.press('Enter')
                assert '肺动脉，含氧相对较低' in result.inner_text()
                assert page.evaluate('document.activeElement.textContent') == '下一步'
                next_step.click()
                assert '肺毛细血管' in result.inner_text() and '由较低转为较高' in result.inner_text()
                select_a = lab.get_by_role('combobox', name='比较血管A', exact=True)
                select_b = lab.get_by_role('combobox', name='比较血管B', exact=True)
                select_a.select_option('pulmonary_vein')
                select_b.select_option('systemic_artery')
                rows = lab.locator('tbody tr')
                assert rows.nth(1).inner_text().split() == ['类别', '静脉', '动脉']
                assert rows.nth(3).inner_text().count('含氧相对较高') == 2
                page.reload()
                page.get_by_role('button', name='生物 · 血液循环', exact=True).click()
                assert '肺毛细血管' in result.inner_text()
                assert select_a.input_value() == 'pulmonary_vein' and select_b.input_value() == 'systemic_artery'
                assert '已恢复' in lab.get_by_role('status').inner_text()
                for _ in range(17):
                    next_step.click()
                assert next_step.is_disabled() and '右心房' in result.inner_text()
                assert '回到起点 2 次' in lab.inner_text()
                lab.get_by_role('button', name='重置探索', exact=True).click()
                assert previous.is_disabled() and '右心房' in result.inner_text()
                assert select_a.input_value() == 'pulmonary_artery'
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                themes = []
                for theme in ('light', 'dark'):
                    page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme', theme)
                    contrast = lab.evaluate(r"""lab=>{
                      const rgb=v=>v.match(/[\d.]+/g).slice(0,3).map(Number);
                      const lum=v=>rgb(v).map(n=>{n/=255;return n<=.04045?n/12.92:((n+.055)/1.055)**2.4;}).reduce((s,n,i)=>s+n*[.2126,.7152,.0722][i],0);
                      const ratio=(a,b)=>{a=lum(a);b=lum(b);return (Math.max(a,b)+.05)/(Math.min(a,b)+.05);};
                      const current=getComputedStyle(lab.querySelector('[aria-current=step]'));
                      return {note:ratio(getComputedStyle(lab.querySelector('.il-note')).color,getComputedStyle(lab.closest('.labs-workspace')).backgroundColor),
                        currentText:ratio(current.color,current.backgroundColor),currentBorder:ratio(current.borderColor,current.backgroundColor)};
                    }""")
                    assert contrast['note'] >= 4.5 and contrast['currentText'] >= 4.5 and contrast['currentBorder'] >= 3, (theme, contrast)
                    themes.append(dict(theme=theme, contrast=contrast))
                    lab.screenshot(path=output / f'circulation-{theme}-{width}.png')
                lifecycle = page.evaluate("""()=>{
                  const host=document.createElement('div');document.body.append(host);window.circulationCallbacks=0;
                  const lab=GangyiInteractiveLabs.mount(host,{type:'circulation_lab'},{contentVersion:1,
                    state:{schemaVersion:1,contentVersion:1,step:21,selectedVesselId:'pulmonary_artery',comparisonVesselId:'pulmonary_vein'},onChange(){circulationCallbacks++}});
                  const invalidRestored=host.textContent.includes('旧草稿不符合')&&lab.getState().step===0;
                  const button=[...host.querySelectorAll('button')].find(b=>b.textContent==='下一步');lab.destroy();button.click();host.remove();
                  return {invalidRestored,callbacksAfterDestroy:circulationCallbacks};
                }""")
                assert lifecycle['invalidRestored'] and lifecycle['callbacksAfterDestroy'] == 0
                assert not errors, errors
                views.append(dict(width=width, keyboardFocus=True, relativeOxygenAndKindSeparate=True, localRefreshRestored=True,
                    cycleBoundaryAndReset=True, themes=themes, lifecycle=lifecycle, pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    report = dict(componentBrowserPassed=True, paidModelRequests=0, views=views,
        classroomDatabaseRestartVerified=False, realModelTeachingEvaluated=False)
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
