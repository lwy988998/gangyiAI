"""逐空候选的真实DOM、恢复与20空边界；不以静态刷新冒充课堂数据库恢复。"""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright


def main(output):
    root = Path(__file__).resolve().parents[1]
    output.mkdir(parents=True, exist_ok=False)

    class Handler(SimpleHTTPRequestHandler):
        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=str(root / 'public')))
    Thread(target=server.serve_forever, daemon=True).start()
    reports = []
    try:
        with sync_playwright() as runner:
            browser = runner.chromium.launch(headless=True, channel='msedge')
            for width in (1280, 390):
                page = browser.new_page(viewport=dict(width=width, height=1000))
                errors = []
                page.on('pageerror', lambda error, errors=errors: errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/interactive-labs.html')
                page.get_by_role('button', name='英语 · 逐空选项', exact=True).click()
                lab = page.locator('[data-lab-type=cloze_lab]')
                assert lab.get_attribute('data-cloze-mode') == 'multiple_choice'
                first, second = [lab.get_by_role('combobox', name=f'第{i}空', exact=True) for i in (1, 2)]
                assert first.locator('option').evaluate_all("rows=>rows.map(row=>row.value)") == ['', 'because', 'and', 'but']
                assert second.locator('option').evaluate_all("rows=>rows.map(row=>row.value)") == ['', 'and', 'but', 'although']
                first.focus()
                first.select_option('and')
                assert not second.locator('option[value=and]').is_disabled()
                second.focus()
                second.select_option('and')
                assert page.evaluate("document.activeElement.getAttribute('aria-label')") == '第2空'
                lab.get_by_role('textbox', name='解释第2空的选择（可不填）').fill('这是第二空的理由 🌱')
                assert '每个空位有自己的候选项' in lab.inner_text()
                assert '已选择 2/2 空，尚未作正确性评价' in lab.locator('.il-lab-result').inner_text()
                lab.get_by_text('查看带有当前选择的全文', exact=True).click()
                assert lab.locator('details p').inner_text() == 'I stayed home and it was raining, and I finished my reading.'
                page.reload()
                page.get_by_role('button', name='英语 · 逐空选项', exact=True).click()
                assert first.input_value() == second.input_value() == 'and'
                assert lab.get_by_role('textbox', name='解释第2空的选择（可不填）').input_value() == '这是第二空的理由 🌱'
                assert '已恢复' in lab.get_by_role('status').inner_text()
                for theme in ('light', 'dark'):
                    page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme', theme)
                    assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                    lab.screenshot(path=output / f'cloze-choice-{theme}-{width}.png')
                maximum = page.evaluate('''()=>{
                  const host=document.createElement('div');document.querySelector('.labs-workspace').append(host);
                  let callbacks=0;
                  const config={type:'cloze_lab',datasetId:'course_cloze',mode:'multiple_choice',sourceLabel:'自编20空布局（协议验证）',
                    fragments:Array.from({length:21},(_,i)=>'Text '+i+' '),
                    gapOptions:Array.from({length:20},(_,i)=>[{id:'a',text:'word'+i},{id:'b',text:'other'+i}])};
                  const mounted=GangyiInteractiveLabs.mount(host,config,{contentVersion:2,onChange(){callbacks++}});
                  const fields=host.querySelectorAll('.il-cloze-gap select');
                  fields[0].value='a';fields[0].dispatchEvent(new Event('change'));
                  fields[19].focus();fields[19].value='a';fields[19].dispatchEvent(new Event('change'));
                  const reason=host.querySelector('textarea');reason.value='末空理由 🌱';reason.dispatchEvent(new Event('input'));
                  const state=mounted.getState(),observation=GangyiInteractiveCloze.calculate(config,state,2);
                  const count=fields.length, scoped=observation.gaps[0].selectedText==='word0'&&observation.gaps[19].selectedText==='word19';
                  const noOccupancy=!fields[19].querySelector('option[value=a]').disabled;
                  const noOverflow=document.documentElement.scrollWidth<=innerWidth+1;
                  const before=callbacks;mounted.destroy();fields[19].dispatchEvent(new Event('change'));
                  host.remove();return {count,scoped,noOccupancy,noOverflow,focusedGap:state.focusedGap,lastReason:state.reasons[19],
                    callbacksWorked:before>0,unmounted:callbacks===before};
                }''')
                assert maximum == dict(count=20, scoped=True, noOccupancy=True, noOverflow=True, focusedGap=19,
                    lastReason='末空理由 🌱', callbacksWorked=True, unmounted=True)
                assert not errors, errors
                reports.append(dict(width=width, independentBanksRendered=True, sharedIdNotDisabled=True,
                    textAndReasonRestored=True, focusRetained=True, maximum=maximum, pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    result = dict(passed=True, paidModelRequests=0, classroomDatabaseRestartVerified=False, views=reports)
    (output / 'report.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(result, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
