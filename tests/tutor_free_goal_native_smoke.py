"""真实原生驱动经现有调度器执行自由目标，验证冻结、预检、预算及归档。"""
import argparse
import copy
import json
from pathlib import Path
import sys
import threading
from http.server import ThreadingHTTPServer

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import tutor_experiment as experiment
from free_goal_eval_smoke import provider_class


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("driver", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    case = {"id": "free-monotonicity", "goal": "我想学会判断函数的单调性", "turns": [
        {"type": "prepare_next", "courseId": "$generated", "topicId": "$first",
         "text": "请准备完整深度讲义", "process": "quantum"},
        {"type": "control", "command": "pause", "taskId": "$latest"},
        {"type": "control", "command": "resume", "taskId": "$latest"},
        {"type": "lesson_start", "courseId": "$generated", "lessonId": "$latest"},
        {"type": "question_answer", "courseId": "$generated", "lessonId": "$latest",
         "sectionId": "$latestQuestion", "view": "practice", "text": "系数为正，x增大时函数值增大"}]}
    dataset = {"schemaVersion": 1, "kind": "free_goal_tutor_dataset", "datasetId": "free-goal-protocol-v1", "cases": [case]}
    dataset_path = args.output / "dataset.json"
    experiment.benchmark.write_json(dataset_path, dataset)
    preflight = args.output / "preflight"
    experiment.prepare(dataset_path, args.driver, preflight, limit_tokens=1000000, limit_requests=40)
    checked = experiment.execute(preflight)
    assert checked["status"] == "completed" and not checked["allTurnsExecuted"], checked
    assert checked["budget"]["httpRequests"] == checked["paidModelRequests"] == 0
    preview_report = experiment.evaluate_native(preflight)
    assert preview_report["programChecksPassed"] == 0

    calls = []
    server = ThreadingHTTPServer(("127.0.0.1", 0), provider_class(True, calls))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    fixture = args.output / "fixture"
    try:
        experiment.prepare(dataset_path, args.driver, fixture, limit_tokens=1000000, limit_requests=40)
        result = experiment.execute(fixture, mode="fixture", fixture_url=f"http://127.0.0.1:{server.server_port}/v1")
        assert result["status"] == "completed" and result["allTurnsExecuted"], result
        assert result["observedTurns"] == result["expectedTurns"] == 6
        assert result["budget"]["httpRequests"] == len(calls) > 0
        report = experiment.evaluate_native(fixture)
        assert report["programChecksPassed"] == 1 and report["modelQuality"] is None and not report["releaseEligible"]
        native = experiment.benchmark.load_json(fixture / "cases/000.json")
        original_result = experiment.benchmark.load_json(fixture / "runs/000/result.json")
        def reject_result(mutator):
            altered = copy.deepcopy(original_result)
            mutator(altered)
            try:
                experiment.free_goal.validate_result(native, altered, "fixture", 6)
            except ValueError:
                return
            raise AssertionError("操作与正式任务输入不一致时仍计为通过")

        reject_result(lambda result: result["turns"][-1]["task"]["event"].update(text="替换为其他回答"))
        reject_result(lambda result: result["turns"][-1]["operation"].update(unfrozenInput="未冻结内容"))
        reject_result(lambda result: result["turns"][2]["task"].update(id="其他控制任务"))
        def replace_course(result):
            result["courseIds"].append("future-course")
            result["turns"][1]["operation"]["courseId"] = "future-course"
            result["turns"][1]["task"]["event"]["courseId"] = "future-course"
        reject_result(replace_course)
        log = fixture / "runs/000/result.json.responses.jsonl"
        records = log.read_text(encoding="utf-8").splitlines()
        changed_prompt = json.loads(records[0])
        changed_prompt["audit"]["unfrozenPrompt"] = True
        records[0] = json.dumps(changed_prompt)
        altered_log = args.output / "altered-prompt.jsonl"
        altered_log.write_text("\n".join(records) + "\n", encoding="utf-8")
        try:
            experiment.audit_response_log(altered_log, original_result["promptAudit"], "fixture")
        except ValueError:
            pass
        else:
            raise AssertionError("请求前提示审计变化未被拒绝")
        first_count = len(calls)
        again = experiment.execute(fixture, mode="fixture", fixture_url=f"http://127.0.0.1:{server.server_port}/v1")
        assert again["status"] == "completed" and len(calls) == first_count
        frozen = fixture / "cases/000.json"
        original = frozen.read_bytes()
        changed = json.loads(original)
        changed["goal"] += "（篡改）"
        frozen.write_text(json.dumps(changed, ensure_ascii=False), encoding="utf-8")
        try:
            experiment.execute(fixture, mode="fixture", fixture_url=f"http://127.0.0.1:{server.server_port}/v1")
        except ValueError:
            pass
        else:
            raise AssertionError("冻结案例改变后仍执行")
        frozen.write_bytes(original)
        assert len(calls) == first_count
        invalid = copy.deepcopy(dataset)
        invalid["cases"][0]["questions"] = [{"expectedAnswer": "预装答案"}]
        invalid_path = args.output / "invalid.json"
        experiment.benchmark.write_json(invalid_path, invalid)
        try:
            experiment.prepare(invalid_path, args.driver, args.output / "invalid-plan")
        except ValueError:
            pass
        else:
            raise AssertionError("自由目标调度器接受了预装答案")
        assert not (args.output / "invalid-plan").exists()
        summary = {"passed": True, "preflightHttpRequests": 0, "fixtureHttpRequests": first_count,
                   "paidModelRequests": 0, "verified": ["实际构建身份核对", "零调用预检",
                   "冻结自由目标、动态教学与暂停恢复经原调度器执行", "原始流式日志及预算归档审计",
                   "完成后重复执行不发送请求", "拒绝冻结输入变化与预装答案",
                   "拒绝正式输入、额外操作字段、动态课程、控制回执及提示审计不一致"],
                   "qualityEvaluated": False, "releaseEligible": False}
        experiment.benchmark.write_json(args.output / "summary.json", summary)
        print(json.dumps(summary, ensure_ascii=False))
    finally:
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    main()
