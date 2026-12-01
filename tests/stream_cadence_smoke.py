"""实际服务到公共订阅客户端的连续性回归；仅临时数据库与本机模拟模型。"""
import argparse
import io
import json
from pathlib import Path
import time

from playwright.sync_api import sync_playwright
import classroom_v560_fixture as fixture


class CadenceFixture(fixture.FixtureAI):
    model_times = []
    marker_at = None

    def do_POST(self):
        raw = self.rfile.read(int(self.headers["Content-Length"]))
        request = json.loads(raw)
        if not any("流式连续性回归" in str(item.get("content", "")) for item in request.get("messages", [])):
            self.rfile = io.BytesIO(raw)
            return super().do_POST()
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        gap = any("尾片等待" in str(item.get("content", "")) for item in request["messages"])
        if gap:
            pieces = ['{"title":"连续性课程","summary":"首段', "尾片标记",
                      '结束","courseStructure":[{"stage":"观察函数","goal":"理解变化","topics":["比较变化"]}]}']
        else:
            pieces = [f"连续输出片段{index:03d}。" for index in range(150)]
        for index, text in enumerate(pieces):
            if gap and index:
                time.sleep(.005 if index == 1 else .7)
            chunk = {"model": "local-cadence-fixture", "choices": [{"delta": {"content": text}, "finish_reason": None}]}
            self.wfile.write(("data: " + json.dumps(chunk, ensure_ascii=False) + "\n\n").encode())
            self.wfile.flush()
            timestamp = time.time() * 1000
            type(self).model_times.append(timestamp)
            if gap and index == 1:
                type(self).marker_at = timestamp
            if not gap:
                time.sleep(.02)
        self.wfile.write(b"data: [DONE]\n\n")
        self.wfile.flush()


def batch_metrics(samples):
    batches = []
    for item in samples:
        if not batches or item["at"] - batches[-1] > 5:
            batches.append(item["at"])
    gaps = sorted(right - left for left, right in zip(batches, batches[1:]))
    return {"batches": len(batches), "medianGapMs": gaps[len(gaps) // 2] if gaps else 0,
            "maxGapMs": max(gaps, default=0)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    fixture.FixtureAI = CadenceFixture
    reports = []
    with fixture.start_session(args.executable) as (info, api, _), sync_playwright() as runner:
        browser = runner.chromium.launch(headless=True, channel="msedge")
        try:
            for mode in ("websocket", "fallback_closed", "handshake_pending", "structured_gap"):
                page = browser.new_page()
                errors = []
                page.on("pageerror", lambda error: errors.append(str(error)))
                if mode in ("fallback_closed", "handshake_pending"):
                    page.add_init_script("""window.WebSocket=class extends EventTarget{
                      static OPEN=1;readyState=0;
                      constructor(){super();MODE_CLOSE}
                      send(){}
                      close(){if(this.readyState===3)return;this.readyState=3;setTimeout(()=>this.dispatchEvent(new Event('close')),0)}
                    }""".replace("MODE_CLOSE", "setTimeout(()=>this.close(),0)" if mode == "fallback_closed" else ""))
                page.goto(info["base"] + "/")
                if not page.evaluate("Boolean(window.GangyiAgent)"):
                    page.add_script_tag(url=info["base"] + "/learning-agent.js")
                CadenceFixture.model_times = []
                CadenceFixture.marker_at = None
                if mode == "structured_gap":
                    task = api("/api/generate-plan", {"goal": "流式连续性回归：尾片等待", "mode": "deep", "requestId": "cadence-gap"})
                else:
                    value = api("/api/independent-chat/send", {"lessonId": info["lessonId"], "text": "流式连续性回归 " + mode,
                        "requestId": "cadence-" + mode, "webEnabled": False})
                    task = value.get("task") or value["chat"]["activeTask"]
                page.evaluate("""id=>{
                  window.cadence=[];window.cadenceDone=false;
                  GangyiAgent.watch(id,{onEvent(event){
                    if(event.type==='delta')cadence.push({at:Date.now(),text:event.text||'',receivedAtMs:event.receivedAtMs});
                    return false;
                  },onState(task){if(!['pending','running'].includes(task.status))cadenceDone=true}});
                }""", task["id"])
                page.wait_for_function("window.cadenceDone", timeout=30000)
                samples = page.evaluate("cadence")
                assert not errors, errors
                if mode == "structured_gap":
                    marker = next(item for item in samples if "尾片标记" in item["text"])
                    delay = marker["at"] - CadenceFixture.marker_at
                    assert delay < 250, f"尾片被保留到下一片才投递：{delay}ms"
                    report = {"mode": mode, "markerDelayMs": delay,
                              "timestampShiftMs": marker["receivedAtMs"] - CadenceFixture.marker_at}
                else:
                    expected = "".join(f"连续输出片段{index:03d}。" for index in range(150))
                    assert "".join(item["text"] for item in samples) == expected, mode
                    report = {"mode": mode, "events": len(samples), **batch_metrics(samples)}
                    limit = 70 if mode == "websocket" else 200
                    assert report["medianGapMs"] < limit, report
                    assert report["batches"] >= (65 if mode == "websocket" else 20), report
                reports.append(report)
                page.close()
        finally:
            browser.close()
    result = {"passed": True, "paidModelRequests": 0,
              "scope": "实际服务到公共客户端；不含完整课堂DOM渲染或真实模型首响", "reports": reports}
    (args.output / "report.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False))


if __name__ == "__main__":
    main()
