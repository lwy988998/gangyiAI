"""验证自由目标入口经过真实主控建课；本机模拟提供方不证明教学质量。"""
import argparse
import io
import json
import os
from pathlib import Path
import subprocess
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def parse_content(value):
    try:
        return json.loads(value)
    except (ValueError, TypeError):
        return None


def provider_class(dynamic, calls):
    base = BaseHTTPRequestHandler
    if dynamic:
        from deep_course_integration_smoke import DeepFixture
        base = DeepFixture

    class Provider(base):
        def log_message(self, *_args):
            pass

        def do_POST(self):
            raw = self.rfile.read(int(self.headers["Content-Length"]))
            request = json.loads(raw)
            calls.append(request)
            if dynamic:
                context = next((value for entry in request["messages"]
                                if isinstance(value := parse_content(entry.get("content", "")), dict)
                                and "event" in value), None)
                if context and context["event"]["type"] == "lesson_start":
                    event = context["event"]
                    results = [item for entry in request["messages"]
                               if isinstance(value := parse_content(entry.get("content", "")), dict)
                               for item in value.get("toolResults", [])]
                    lesson = next((item["result"] for item in results
                                   if "sections" in item.get("result", {})), None)
                    if not lesson:
                        decision = {"actions": [{"id": "read", "tool": "read_lesson",
                                    "args": {"lessonId": event["lessonId"]}}], "state": "continue", "message": ""}
                    else:
                        explanation = next(item for item in lesson["sections"] if item["kind"] == "explanation")
                        question = next(item for item in lesson["sections"] if item["kind"] == "question")
                        decision = {"actions": [{"id": "focus", "tool": "select_teaching_focus", "args": {
                            "lessonId": event["lessonId"], "sectionId": explanation["id"],
                            "practiceSectionId": question["id"]}}], "state": "waiting_student",
                            "message": "本轮练习共一道题，请说明函数的变化趋势。"}
                        decision["teaching"] = {"helpType": "explanation", "demonstratedQuestions": []}
                    decision.setdefault("teaching", {"helpType": "explanation", "demonstratedQuestions": []})
                    self.send_decision(decision)
                    return
                self.rfile = io.BytesIO(raw)
                return super().do_POST()
            outline = {"title": "自由目标隔离课程", "summary": "仅验证产品建课协议",
                       "courseStructure": [{"stage": "观察函数", "goal": "理解变化趋势",
                                            "topics": ["函数单调性的含义", "判断变化趋势"]}]}
            self.send_decision(outline)

        def send_decision(self, decision):
            value = json.dumps(decision, ensure_ascii=False)
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            for start in range(0, len(value), 19):
                chunk = {"model": "free-goal-protocol-fixture", "choices": [
                    {"delta": {"content": value[start:start + 19]}, "finish_reason": None}]}
                self.wfile.write(("data: " + json.dumps(chunk) + "\n\n").encode())
            self.wfile.write(b"data: [DONE]\n\n")
            self.wfile.flush()

    return Provider


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--dynamic", action="store_true", help="检查生成课时、首次教学和真实作答闭环")
    parser.add_argument("--pause", action="store_true", help="在备课单轮保存后暂停再恢复")
    parser.add_argument("--resume", action="store_true", help="在暂停检查点退出进程，再启动独立进程恢复")
    args = parser.parse_args()
    if args.resume:
        args.pause = True
    if args.pause:
        args.dynamic = True
    args.output.mkdir(parents=True, exist_ok=False)
    calls = []

    server = ThreadingHTTPServer(("127.0.0.1", 0), provider_class(args.dynamic, calls))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    env = dict(os.environ, AI_BASE_URL=f"http://127.0.0.1:{server.server_port}/v1",
               AI_API_KEY="isolated-local-fixture", AI_MODEL="free-goal-protocol-fixture",
               GANGYI_EVAL_MODE="mock", GANGYI_EVAL_MAX_CALLS="30" if args.dynamic else "3")
    # 不继承历史付费授权或预算文件，模型地址始终为本次回环服务。
    for name in ("GANGYI_EVAL_DECISION_FILE", "GANGYI_EVAL_BUDGET_FILE", "GANGYI_EVAL_RESUME"):
        env.pop(name, None)

    def run(name, case, **overrides):
        case_path = args.output / (name + ".json")
        case_path.write_text(json.dumps(case, ensure_ascii=False), encoding="utf-8")
        return subprocess.run([str(args.executable.resolve()), str(case_path.resolve()),
                               str((args.output / (name + ".db")).resolve()),
                               str((args.output / (name + ".result.json")).resolve())],
                              env=dict(env, **overrides), capture_output=True, text=True, encoding="utf-8", timeout=60)

    case = {"id": "free-goal-protocol", "entry": "free_goal", "goal": "我想学会判断函数的单调性",
            "mode": "deep", "capturePrompts": True}
    if args.dynamic:
        case["turns"] = [
            {"type": "prepare_next", "courseId": "$generated", "topicId": "$first",
             "text": "请准备完整深度讲义"},
            {"type": "lesson_start", "courseId": "$generated", "lessonId": "$latest"},
            {"type": "question_answer", "courseId": "$generated", "lessonId": "$latest",
             "sectionId": "$latestQuestion", "view": "practice", "text": "系数为正，x增大时函数值增大"}]
    if args.pause:
        case["turns"][0]["process"] = "quantum"
        case["turns"][1:1] = [
            {"type": "control", "command": "pause", "taskId": "$latest"},
            {"type": "control", "command": "resume", "taskId": "$latest"}]
    try:
        if args.resume:
            initial = run("generated", case, GANGYI_EVAL_STOP_AFTER_TURNS="3")
            assert initial.returncode == 0, initial.stderr
            partial_output = (args.output / "generated.result.json").read_bytes()
            partial = json.loads(partial_output)
            assert len(partial["turns"]) == 3 and partial["turns"][-1]["task"]["status"] == "paused"
            journal_path = args.output / "generated.result.json.responses.jsonl"
            first_journal = journal_path.read_bytes()
            first_request_ids = {request["id"] for request in partial["httpRequests"]}
            assert first_request_ids
            result = run("generated", case, GANGYI_EVAL_RESUME="1")
        else:
            result = run("generated", case)
        if result.returncode:
            raise AssertionError(result.stdout + result.stderr)
        saved = json.loads((args.output / "generated.result.json").read_text(encoding="utf-8"))
        assert len(calls) >= 1, calls
        expected_calls = len(calls)
        if args.resume:
            assert saved["resumeCount"] == 1
            assert saved["turns"][:3] == partial["turns"]
            assert journal_path.read_bytes().startswith(first_journal)
            assert first_request_ids <= {request["id"] for request in saved["httpRequests"]}
            assert len(saved["promptAudit"]) == len(calls)
            stable_output = (args.output / "generated.result.json").read_bytes()
            changed = run("generated", dict(case, goal=case["goal"] + "（修改）"), GANGYI_EVAL_RESUME="1")
            assert changed.returncode != 0
            assert (args.output / "generated.result.json").read_bytes() == stable_output
            stable_journal = journal_path.read_bytes()
            journal_path.write_bytes(b"!" + stable_journal[1:])
            corrupt = run("generated", case, GANGYI_EVAL_RESUME="1")
            assert corrupt.returncode != 0
            assert (args.output / "generated.result.json").read_bytes() == stable_output
            journal_path.write_bytes(stable_journal)
            assert len(calls) == expected_calls, "恢复校验失败不能发送请求"
            # 模拟数据库已经提交而检查点尚未替换：重放控制回执和原事件必须保持幂等。
            final_task_ids = [turn["task"]["id"] for turn in saved["turns"]]
            resumed_control_version = saved["turns"][3]["task"]["controlVersion"]
            (args.output / "generated.result.json").write_bytes(partial_output)
            replayed = run("generated", case, GANGYI_EVAL_RESUME="1")
            assert replayed.returncode == 0, replayed.stderr
            saved = json.loads((args.output / "generated.result.json").read_text(encoding="utf-8"))
            assert saved["resumeCount"] == 2
            assert [turn["task"]["id"] for turn in saved["turns"]] == final_task_ids
            assert saved["turns"][3]["task"]["controlVersion"] == resumed_control_version
            assert len(saved["lessons"]) == 1
            assert len(calls) == expected_calls, "数据库领先检查点时不能重新发送已完成模型请求"
            assert journal_path.read_bytes() == stable_journal
        assert saved["initialSeededCourseCount"] == saved["initialSeededQuestionCount"] == 0
        assert len(saved["courseIds"]) == 1, saved["turns"]
        task = saved["turns"][0]["task"]
        assert task["course"]["id"] == saved["courseIds"][0]
        assert task["status"] in ("ready", "completed"), task
        assert case["goal"] in json.dumps(calls[0], ensure_ascii=False)
        if args.dynamic:
            assert len(saved["turns"]) == (6 if args.pause else 4), [(t["event"]["type"], t["task"]["status"], t["task"].get("error")) for t in saved["turns"]]
            lesson = saved["lessons"][0]
            assert lesson["id"] == saved["lessonId"] and lesson["entered"]
            assert saved["turns"][1]["displayedSections"] == []
            start = next(turn for turn in saved["turns"] if turn["event"]["type"] == "lesson_start")
            assert start["displayedSections"]
            answer = saved["turns"][-1]
            assert answer["task"]["status"] in ("ready", "waiting_student", "completed"), answer
            actual = next(item for item in answer["currentInputs"]
                          if item["requestId"] == answer["event"]["requestId"])
            assert actual["text"] == case["turns"][-1]["text"]
            assert actual["sectionId"] == answer["event"]["sectionId"]
            assert actual["questionId"]
            assert saved["lessonViews"][0].get("evaluations"), saved["lessonViews"]
            if args.pause:
                partial, paused, resumed = saved["turns"][1:4]
                assert partial["task"]["status"] == "pending"
                assert paused["task"]["status"] == "paused"
                assert partial["task"]["id"] == paused["task"]["id"] == resumed["task"]["id"]
                assert partial["task"]["completedActions"]
                assert paused["task"]["calls"] == partial["task"]["calls"]
                assert resumed["task"]["controlVersion"] > paused["task"]["controlVersion"]
                assert len(saved["lessons"]) == 1
                assert all(key in resumed["task"]["completedActions"] for key in partial["task"]["completedActions"])
        for field, value in (("questions", []), ("concept", "预装讲解"), ("fixtureMode", True)):
            rejected = run("reject-" + field, dict(case, **{field: value}))
            assert rejected.returncode != 0, field
            assert not (args.output / ("reject-" + field + ".db")).exists(), field
        overwritten = run("generated", case)
        assert overwritten.returncode != 0
        assert len(calls) == expected_calls, "拒绝路径不能发送额外请求"
        summary = {"passed": True, "localProviderRequests": len(calls), "paidModelRequests": 0,
                   "verified": ["空库自然语言目标经正式主控保存课程", "使用真实课程回执",
                                "拒绝预装题目、讲解及固定模型演示", "拒绝覆盖旧数据库和证据"],
                   "dynamicProtocolVerified": args.dynamic,
                   "pauseResumeVerified": args.pause,
                   "crossProcessResumeVerified": args.resume,
                   "resumeTamperRejectionVerified": args.resume,
                   "databaseAheadOfCheckpointReplayVerified": args.resume,
                   "notVerified": ["真实模型教学质量"] + ([] if args.resume else ["跨进程恢复"])
                                  + ([] if args.pause else ["暂停恢复"])
                                  + ([] if args.dynamic else ["动态备课作答闭环"])}
        (args.output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
        print(json.dumps(summary, ensure_ascii=False))
    finally:
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    main()
