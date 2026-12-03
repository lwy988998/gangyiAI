"""站点月数据组件的浏览器验证，夹具明确非实测，不冒充气候教学验收。"""
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import sys
from threading import Thread
from playwright.sync_api import sync_playwright

def main(output):
    root=Path(__file__).resolve().parents[1];output.mkdir(parents=True,exist_ok=True)
    fixtures=json.loads((root/'tests/fixtures/interactive-labs-v1.json').read_text(encoding='utf-8'))
    case=next(item for item in fixtures['cases'] if item['config'].get('datasetId')=='course_station')
    class Handler(SimpleHTTPRequestHandler):
        def log_message(self,*_):pass
        def do_GET(self):
            if self.path=='/station-fixture':
                data='''<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="stylesheet" href="/clarity.css"><link rel="stylesheet" href="/deep-course.css"><link rel="stylesheet" href="/interactive-labs-page.css"><script src="/interactive-subjects.js"></script>
<body class="clarity-app labs-page"><main class="labs-main"><h1>站点月数据 · 协议夹具</h1><div id="host"></div></main></body></html>'''.encode()
                self.send_response(200);self.send_header('Content-Type','text/html; charset=utf-8');self.end_headers();self.wfile.write(data)
            else:super().do_GET()
    server=ThreadingHTTPServer(('127.0.0.1',0),functools.partial(Handler,directory=str(root/'public')));Thread(target=server.serve_forever,daemon=True).start();results=[]
    try:
        with sync_playwright() as p:
            browser=p.chromium.launch(channel='msedge',headless=True)
            for width in (1280,390):
                page=browser.new_page(viewport=dict(width=width,height=950));errors=[];page.on('pageerror',lambda error:errors.append(str(error)))
                page.goto(f'http://127.0.0.1:{server.server_port}/station-fixture')
                page.evaluate('''item=>{window.lab=GangyiInteractiveSubjects.mount(document.querySelector('#host'),item.config,{contentVersion:1,state:item.state});}''',case)
                host=page.locator('#host');assert '-15.5' in host.locator('.il-lab-result').inner_text()
                assert '0 mm' in host.locator('.il-lab-result').inner_text()
                assert host.get_by_role('link',name='查看月数据来源').get_attribute('href')==case['config']['sourceUrl']
                assert '来源尚未自动核验' in host.inner_text() and '单年数据不能' in host.inner_text()
                assert host.locator('polyline').count()==2,'缺测月份不能被折线连接'
                assert host.locator('svg circle').count()==11 and host.locator('svg rect').count()==11
                assert host.locator('svg rect').evaluate_all("items=>items.every(node=>Number(node.getAttribute('height'))>=0&&Number(node.getAttribute('y'))>=200)")
                host.get_by_role('combobox',name='观察月份').select_option('2');host.get_by_role('combobox',name='比较月份').select_option('3')
                assert '气温差 缺测' in host.locator('.il-lab-result').inner_text()
                assert '降水差 缺测' in host.locator('.il-lab-result').inner_text()
                saved=page.evaluate('lab.getState()');page.evaluate('lab.destroy()')
                page.evaluate('''({config,state})=>{window.lab=GangyiInteractiveSubjects.mount(document.querySelector('#host'),config,{contentVersion:1,state});}''',dict(config=case['config'],state=saved))
                assert page.evaluate('lab.getState()')==saved
                host.get_by_role('button',name='重置探索',exact=True).click()
                assert host.get_by_role('combobox',name='观察月份').input_value()=='1'
                assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
                page.screenshot(path=output/f'climate-station-{width}.png',full_page=True)
                assert not errors,errors;page.evaluate('lab.destroy()');page.close()
                results.append(dict(width=width,negativeTemperature=True,zeroRainfall=True,missingNotZero=True,missingLineGap=True,largeRainfallWithinPlot=True,stateRemount=True,pageErrors=errors))
            browser.close()
    finally:server.shutdown();server.server_close()
    result=dict(protocolFixtureOnly=True,realStationVerified=False,paidModelRequests=0,views=results)
    (output/'browser-results.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8');print(json.dumps(result,ensure_ascii=False))

if __name__=='__main__':main(Path(sys.argv[1]).resolve())
