"""机械能组件的实际浏览器交互；不调用模型，不冒充课堂数据库恢复。"""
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
                page.get_by_role('button', name='机械能与功', exact=True).click()
                lab = page.locator('[data-lab-type=energy_lab]')
                result = lab.locator('.il-lab-result')
                assert '196 J' in result.inner_text() and '14 m/s' in result.inner_text()
                mass = lab.get_by_role('spinbutton', name='质量（kg）', exact=True)
                height = lab.get_by_role('spinbutton', name='候选高度（m）', exact=True)
                work = lab.get_by_role('spinbutton', name='额外非保守功（J）', exact=True)
                mass.fill('2.015')
                assert mass.evaluate('node=>node.validity.valid')
                assert lab.locator('[data-energy-chart] span').first.evaluate('node=>parseFloat(getComputedStyle(node).fontSize)') >= 12
                mass.fill('4')
                assert '392 J' in result.inner_text() and '14 m/s' in result.inner_text()
                mass.focus()
                mass.press('ArrowUp')
                assert mass.input_value() == '4.01'
                lab.get_by_role('button', name='重置探索', exact=True).click()
                work.fill('-197')
                assert '能量预算不足 1 J' in result.inner_text()
                assert '无对应状态' in lab.locator('[data-energy-chart]').get_attribute('aria-label')
                assert '能量预算不足，无对应状态' in lab.locator('table').inner_text()
                work.fill('-196')
                assert '速率大小 0 m/s' in result.inner_text()
                work.fill('0')
                height.fill('20')
                assert '能量预算不足 196 J' in result.inner_text()
                work.fill('200')
                assert '对应动能 4 J' in result.inner_text() and '速率大小 2 m/s' in result.inner_text()
                previous = result.inner_text()
                work.fill('')
                assert '请填写' in lab.get_by_role('status').inner_text() and result.inner_text() == previous
                work.fill('200')
                mass.fill('0')
                assert '超出' in lab.get_by_role('status').inner_text() and result.inner_text() == previous
                mass.fill('2')
                work.fill('0')
                height.fill('-5')
                assert '候选高度的势能 -98 J' in lab.locator('[data-energy-chart]').get_attribute('aria-label')
                assert lab.locator('svg rect').evaluate_all('nodes=>nodes.some(node=>Number(node.getAttribute("x"))<300)')
                lab.screenshot(path=str(output / f'energy-negative-{width}.png'))
                page.reload()
                page.get_by_role('button', name='机械能与功', exact=True).click()
                assert height.input_value() == '-5' and work.input_value() == '0' and mass.input_value() == '2'
                assert '已恢复' in lab.get_by_role('status').inner_text()
                lab.get_by_role('button', name='重置探索', exact=True).click()
                assert '196 J' in result.inner_text()
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                lab.screenshot(path=str(output / f'energy-default-{width}.png'))
                page.evaluate('''()=>{
                  const host=document.createElement('div');document.body.append(host);window.energyCallbacks=0;
                  const lab=GangyiInteractiveLabs.mount(host,{type:'energy_lab'},{contentVersion:1,onChange(){energyCallbacks++;}});
                  const field=host.querySelector('input');lab.destroy();field.value='4';field.dispatchEvent(new Event('input'));host.remove();
                }''')
                assert page.evaluate('energyCallbacks') == 0
                assert not errors, errors
                views.append(dict(width=width,parameters=True,keyboard=True,energyDeficitHasNoSpeed=True,
                                  negativePotentialShown=True,invalidInputPreservesState=True,
                                  localRefreshRestored=True,reset=True,fractionalValuesRemainNativeValid=True,
                                  chartLabelReadable=True,unmountedStopsCallbacks=True,pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    report = dict(componentBrowserPassed=True,views=views,paidModelRequests=0,classroomDatabaseRestartVerified=False,realModelTeachingEvaluated=False)
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
