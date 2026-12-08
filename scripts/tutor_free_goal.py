"""自由学习目标的冻结输入与执行契约；不生成学科质量成绩。"""
import copy

import tutor_benchmark as benchmark

DATASET_KIND = "free_goal_tutor_dataset"
EXPERIMENT_KIND = "free_goal_tutor_experiment"


def native_case(case):
    result = copy.deepcopy(case)
    result.update(entry="free_goal", capturePrompts=True)
    result.setdefault("mode", "deep")
    result.setdefault("turns", [])
    return result


def validate_dataset(dataset):
    if (dataset.get("kind") != DATASET_KIND or type(dataset.get("schemaVersion")) is not int
            or dataset["schemaVersion"] != 1 or not benchmark.nonblank(dataset.get("datasetId"))
            or not isinstance(dataset.get("cases"), list) or not dataset["cases"]):
        raise ValueError("自由目标数据集版本、身份或案例列表无效。")
    seen = set()
    for case in dataset["cases"]:
        if (not isinstance(case, dict) or set(case) - {"id", "entry", "goal", "mode", "turns", "capturePrompts"}
                or not benchmark.nonblank(case.get("id")) or case["id"] in seen
                or not benchmark.nonblank(case.get("goal")) or len(case["goal"]) > 12000
                or case.get("entry", "free_goal") != "free_goal" or case.get("mode", "deep") not in ("lite", "deep")
                or case.get("capturePrompts", True) is not True):
            raise ValueError("自由目标案例不能预装题目、参考答案、讲解或固定模型演示。")
        seen.add(case["id"])
        turns = case.get("turns", [])
        if not isinstance(turns, list) or len(turns) > 100:
            raise ValueError("自由目标后续操作必须为不超过一百项的列表。")
        for event in turns:
            if (not isinstance(event, dict) or event.get("type") not in
                    ("chat", "prepare_next", "lesson_start", "question_answer", "control")
                    or "requestId" in event or "role" in event
                    or event.get("process", "complete") not in ("complete", "quantum", "none")):
                raise ValueError("自由目标操作类型、执行方式或请求身份无效。")
            if event["type"] == "control" and event.get("command") not in ("pause", "resume", "cancel", "retry"):
                raise ValueError("自由目标控制命令无效。")
            if event["type"] == "lesson_start" and set(event) - {"type", "courseId", "lessonId", "process"}:
                raise ValueError("首次教学使用产品开课入口，不能附加会被忽略的输入字段。")
    return {"reviewStatus": "engineering_protocol_unreviewed"}


def events_for(native):
    return [{"type": "plan_course", "goal": native["goal"], "mode": native.get("mode", "deep")}, *native["turns"]]


def validate_result(native, result, mode, expected_turns):
    if (result.get("schema") != "free-goal-evaluation-v2" or result.get("initialSeededCourseCount") != 0
            or result.get("initialSeededQuestionCount") != 0):
        raise ValueError("结果不是从空库启动的自由目标执行。")
    expected = events_for(native)
    turns = result.get("turns", [])
    if not isinstance(turns, list) or not 0 < len(turns) <= expected_turns == len(expected):
        raise ValueError("自由目标结果轮数无效。")
    courses = result.get("courseIds", [])
    latest_lesson = ""
    latest_task = ""
    latest_course = ""
    for index, turn in enumerate(turns):
        source = expected[index]
        actual = turn["operation"]
        if (actual.get("requestId") != f"free-goal-turn-{index}"
                or turn.get("processMode") != source.get("process", "complete")):
            raise ValueError("自由目标操作序号或执行方式未匹配冻结输入。")
        allowed_keys = (set(source) - {"process"}) | {"requestId"}
        if source.get("sectionId") == "$latestQuestion":
            allowed_keys.add("sectionVersion")
        if set(actual) != allowed_keys:
            raise ValueError("自由目标操作出现未冻结的额外字段或缺少字段。")
        for key, value in source.items():
            if key == "process":
                continue
            bound = actual.get(key)
            if value == "$generated" and key == "courseId":
                valid = benchmark.nonblank(bound) and bound == latest_course and bound in courses
            elif value == "$latest" and key in {"lessonId", "taskId"}:
                valid = bound == (latest_lesson if key == "lessonId" else latest_task) and benchmark.nonblank(bound)
            elif value == "$first" and key == "topicId":
                valid = benchmark.nonblank(bound) and not bound.startswith("$") and turn["task"]["event"].get(key) == bound
            elif value == "$latestQuestion" and key == "sectionId":
                inputs = [item for item in turn.get("currentInputs", [])
                          if item.get("requestId") == actual["requestId"]]
                valid = (len(inputs) == 1 and inputs[0].get("sectionId") == bound
                         and benchmark.nonblank(inputs[0].get("questionId"))
                         and type(actual.get("sectionVersion")) is int and actual["sectionVersion"] > 0)
            else:
                valid = bound == value
            if not valid:
                raise ValueError("自由目标操作或动态身份未匹配冻结输入。")
        task = turn["task"]
        if source["type"] == "control":
            if task["id"] != actual.get("taskId"):
                raise ValueError("控制回执没有绑定原任务。")
        elif source["type"] == "lesson_start":
            if (task["event"].get("type") != "lesson_start"
                    or task["event"].get("lessonId") != actual.get("lessonId")
                    or task["event"].get("courseId") != actual.get("courseId")
                    or task["event"].get("requestId") != "lesson-start:" + actual["lessonId"]):
                raise ValueError("首次教学任务未绑定产品入口及实际课时。")
        elif any(task["event"].get(key) != value for key, value in actual.items()):
            raise ValueError("正式主控输入与冻结操作不符。")
        if isinstance(task.get("course"), dict):
            latest_course = task["course"]["id"]
            if latest_course not in courses:
                raise ValueError("生成课程回执不在保存结果中。")
        latest_task = task["id"]
        if isinstance(task.get("lesson"), dict):
            latest_lesson = task["lesson"]["id"]
        explicit_retry = (index + 1 < len(expected) and expected[index + 1].get("type") == "control"
                          and expected[index + 1].get("command") in {"retry", "resume"}
                          and expected[index + 1].get("taskId") == "$latest")
        allowed_intermediate = (source.get("process") in {"quantum", "none"}
                                or source.get("command") in {"pause", "cancel"}
                                or (task["status"] == "failed" and explicit_retry))
        if index < len(turns) - 1 and task["status"] not in {"ready", "waiting_student", "completed"} and not allowed_intermediate:
            raise ValueError("自由目标在未完成操作后继续了新操作。")
    if mode == "preflight":
        if (result.get("httpRequestCount") != 0 or not result.get("promptAudit") or len(turns) != 1
                or turns[0]["task"].get("failure", {}).get("kind") != "eval_call_limit"):
            raise ValueError("自由目标零调用预检未在第一次发送前停止。")
        return {"observedTurns": 1, "expectedTurns": expected_turns, "allTurnsExecuted": False,
                "httpRequests": 0, "qualityEvaluated": False, "entry": "free_goal"}
    latest_states = {turn["task"]["id"]: turn["task"] for turn in turns}
    failure = next((task.get("failure", {}).get("kind", "unknown")
                    for task in latest_states.values() if task["status"] == "failed"), None)
    complete = (len(turns) == expected_turns and turns[-1]["task"]["status"] in {"ready", "waiting_student", "completed"})
    coverage = {"observedTurns": len(turns), "expectedTurns": expected_turns,
                "allTurnsExecuted": complete and not failure, "httpRequests": result["httpRequestCount"],
                "qualityEvaluated": False, "entry": "free_goal"}
    if failure or not complete:
        coverage["executionFailureKind"] = failure or "incomplete_free_goal"
    return coverage
