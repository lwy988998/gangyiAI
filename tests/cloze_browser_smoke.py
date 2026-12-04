"""真实浏览器验证选词、逐空理由和安全原文；静态刷新不冒充课堂数据库恢复。"""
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
                page.get_by_role('button', name='英语 · 语境选词', exact=True).click()
                lab = page.locator('[data-lab-type=cloze_lab]')
                first = lab.get_by_role('combobox', name='第1空', exact=True)
                second = lab.get_by_role('combobox', name='第2空', exact=True)
                first.focus()
                first.select_option('because')
                assert second.locator('option[value=because]').is_disabled()
                lab.get_by_role('textbox', name='解释第1空的选择（可不填）').fill('后文给出原因，但这还需要结合语境讨论。')
                second.focus()
                second.select_option('and')
                lab.get_by_role('textbox', name='解释第2空的选择（可不填）').fill('这里增加另一个动作。')
                focus = lab.get_by_role('combobox', name='说明哪个空', exact=True)
                focus.focus()
                focus.select_option('0')
                reason = lab.get_by_role('textbox', name='解释第1空的选择（可不填）')
                assert reason.input_value().startswith('后文给出原因')
                lab.get_by_text('查看带有当前选择的全文', exact=True).click()
                assert lab.locator('details p').inner_text() == 'I stayed home because it was raining, and I finished my reading.'
                assert lab.locator('.il-lab-result').inner_text() == '已选择 2/2 空，尚未作正确性评价。'
                fragments = lab.locator('.il-cloze-passage').evaluate("node=>[...node.childNodes].filter(n=>n.nodeType===3).map(n=>n.data)")
                assert fragments == ['I stayed home ', ' it was raining, ', ' I finished my reading.']
                before = json.loads(page.evaluate("localStorage.getItem('gangyi-lab-demo:cloze')"))
                reason.fill('🌱' * 121)
                assert '之前的有效内容保留' in lab.get_by_role('status').inner_text()
                assert json.loads(page.evaluate("localStorage.getItem('gangyi-lab-demo:cloze')")) == before
                reason.fill('有效理由 🌱')
                page.reload()
                page.get_by_role('button', name='英语 · 语境选词', exact=True).click()
                assert first.input_value() == 'because' and second.input_value() == 'and'
                assert lab.get_by_role('textbox', name='解释第1空的选择（可不填）').input_value() == '有效理由 🌱'
                assert '已恢复' in lab.get_by_role('status').inner_text()
                themes = []
                for theme in ('light', 'dark'):
                    page.evaluate('theme=>document.documentElement.dataset.workspaceTheme=theme', theme)
                    assert page.evaluate('document.documentElement.scrollWidth<=innerWidth+1')
                    contrast = lab.evaluate(r'''lab=>{
                      const rgb=v=>v.match(/[\d.]+/g).slice(0,3).map(Number);
                      const lum=v=>rgb(v).map(n=>{n/=255;return n<=.04045?n/12.92:((n+.055)/1.055)**2.4;}).reduce((s,n,i)=>s+n*[.2126,.7152,.0722][i],0);
                      const ratio=(a,b)=>{a=lum(a);b=lum(b);return (Math.max(a,b)+.05)/(Math.min(a,b)+.05);};
                      const select=getComputedStyle(lab.querySelector('.il-cloze-gap select'));
                      return {note:ratio(getComputedStyle(lab.querySelector('.il-note')).color,getComputedStyle(lab.closest('.labs-workspace')).backgroundColor),
                        input:ratio(select.color,select.backgroundColor)};
                    }''')
                    assert contrast['note'] >= 4.5 and contrast['input'] >= 4.5, (theme, contrast)
                    themes.append(dict(theme=theme, contrast=contrast))
                    lab.screenshot(path=output / f'cloze-{theme}-{width}.png')
                lab.get_by_role('button', name='重置探索', exact=True).click()
                assert first.input_value() == second.input_value() == ''
                assert '已选择 0/2' in lab.locator('.il-lab-result').inner_text()
                lifecycle = page.evaluate('''()=>{
                  const host=document.createElement('div');document.querySelector('.labs-workspace').append(host);
                  let changes=0;const config={type:'cloze_lab',datasetId:'course_cloze',sourceLabel:'上传片段（协议示例）',
                    sourceUrl:'https://example.org/reading',fragments:['  Café 🌱\\n',' <b>原文</b> ',' <img src=x onerror=alert(1)>'],
                    options:[{id:'a',text:'first'},{id:'b',text:'then'}]};
                  const lab=GangyiInteractiveLabs.mount(host,config,{contentVersion:1,
                    state:{schemaVersion:1,contentVersion:1,choices:['unknown',null],reasons:['',''],focusedGap:0},onChange(){changes++}});
                  const invalidRestored=host.textContent.includes('旧草稿与本课版本不符')&&lab.getState().choices.every(x=>x===null);
                  const textOnly=!host.querySelector('b,img')&&host.textContent.includes('<b>原文</b>')&&host.textContent.includes('<img src=x');
                  const source=host.querySelector('a').href;
                  const button=[...host.querySelectorAll('button')].find(b=>b.textContent==='重置探索');
                  lab.destroy();button.click();host.remove();return {invalidRestored,textOnly,source,callbacksAfterDestroy:changes};
                }''')
                assert lifecycle == dict(invalidRestored=True, textOnly=True, source='https://example.org/reading', callbacksAfterDestroy=0)
                assert not errors, errors
                reports.append(dict(width=width, choicesAndReasonsBound=True, reusedOptionDisabled=True,
                    excessiveUtf8ReasonNotSaved=True, localRefreshRestored=True, noAutomaticCorrectness=True,
                    themes=themes, lifecycle=lifecycle, pageErrors=errors))
                page.close()
            browser.close()
    finally:
        server.shutdown()
        server.server_close()
    report = dict(passed=True, paidModelRequests=0, classroomDatabaseRestartVerified=False, views=reports)
    (output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
