#include "application/learning_actions.hpp"
#include "application/course_access.hpp"
#include "agent_curriculum.hpp"
#include "agent_preferences.hpp"
#include "course_service.hpp"
#include "learning_flow.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace gangyi::application {

std::string nowIso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    std::ostringstream out;
    out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return out.str();
}

std::string todayDate() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::ostringstream output;
    output << std::put_time(&local, "%Y-%m-%d");
    return output.str();
}

nlohmann::json yesterdayReviewWindow() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    local.tm_isdst = -1;
    const auto end = std::mktime(&local);
    --local.tm_mday;
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    local.tm_isdst = -1;
    const auto start = std::mktime(&local);
    const auto utc = [](std::time_t instant) {
        std::tm stamp{};
#ifdef _WIN32
        gmtime_s(&stamp, &instant);
#else
        gmtime_r(&instant, &stamp);
#endif
        std::ostringstream output;
        output << std::put_time(&stamp, "%Y-%m-%dT%H:%M:%SZ");
        return output.str();
    };
    std::ostringstream date;
    date << std::put_time(&local, "%Y-%m-%d");
    return {{"date", date.str()}, {"startAt", utc(start)}, {"endAt", utc(end)}};
}

gangyi::AgentAccess localAgentAccess(gangyi::Database& db) {
    // 当前桌面服务共用本机档案；可访问课程列表由服务端读取，不接收客户端扩大范围。
    gangyi::AgentAccess access{"local-profile", {}};
    for (const auto& course : db.listCourses()) if (isActiveCourse(course)) access.courseIds.push_back(course.id);
    return access;
}

nlohmann::json localAgentView(gangyi::Database& db, const std::string& taskId, int afterSeq) {
    nlohmann::json result;
    db.readSnapshot([&] { result = gangyi::agentView(db, localAgentAccess(db), taskId, false, afterSeq); });
    return result;
}

// 批量兼容提交保存一个任务，避免每题提交互相使旧任务过期。
nlohmann::json submitClassroomBatch(gangyi::Database& db, const gangyi::AgentAccess& access, nlohmann::json body) {
    using Json = nlohmann::json;
    if (!body.value("answers", Json()).is_array()) throw std::invalid_argument("答案列表无效");
    if (!body.contains("kind")) body["kind"] = "quiz";
    const auto view = gangyi::agentQuestionView(db, access, body);
    const auto questions = view.at("questions");
    if (questions.size() != body.at("answers").size()) throw std::invalid_argument("题目与作答数量不一致");
    static std::atomic_uint64_t sequence{0};
    const auto request = body.value("requestId", "batch-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++sequence));
    Json inputs = Json::array();
    for (size_t i = 0; i < questions.size(); ++i) {
        auto input = body; input.erase("answers"); input.erase("questions"); input["lessonId"] = view.at("lessonId");
        input["sectionId"] = questions[i].at("sectionId"); input["sectionVersion"] = questions[i].at("sectionVersion");
        input["questionId"] = questions[i].at("questionId"); input["requestId"] = request + ":" + std::to_string(i);
        input["answer"] = body.at("answers").at(i);
        if (input.at("answer").is_null()) { input["action"] = "omitted"; input["question"] = "这道题尚未作答"; }
        else if (input.at("answer") == "unknown") { input["action"] = "unknown"; input["question"] = "我暂时不会这道题"; }
        inputs.push_back(gangyi::agentLegacyEvent(db, access, input));
    }
    const bool unanswered = std::all_of(inputs.begin(), inputs.end(), [](const auto& input) { return input.value("action", "answer") == "omitted" || input.value("action", "answer") == "skip"; });
    return gangyi::agentSubmit(db, access, {{"type", "question_answer"}, {"action", unanswered ? "omitted" : "answer"}, {"requestId", request}, {"courseId", body.at("courseId")},
        {"lessonId", view.at("lessonId")}, {"batchAnswers", inputs}, {"text", "请逐项区分真实作答、不会和漏答，先评价全部实际作答，再讲解，不采用固定通过率。"}});
}

nlohmann::json studyPlanAgentAction(gangyi::Database& db, nlohmann::json body, const std::string& action) {
    static std::mutex manualPlanMutex;
    std::lock_guard<std::mutex> guard(manualPlanMutex);
    static std::atomic_uint64_t sequence{0};
    const auto access = localAgentAccess(db);
    nlohmann::json event;
    if (action == "replan") {
        body["requestId"] = body.value("requestId", "schedule-" + nowIso8601() + "-" + std::to_string(++sequence));
        event = {{"type", "schedule_replan"}, {"requestId", body.at("requestId")}, {"scheduleRequest", body},
            {"text", "我手动请求重新排课。请根据最新时间设置、全部课程和真实表现生成候选安排，保留当前课表与未保存编辑，等待我确认。"}};
        // 重复提交复用同一任务，不再次改变学习版本或生成候选。
        const auto index = nlohmann::json::parse(db.profileMeta("agent-index"), nullptr, false);
        if (index.is_array()) for (const auto& id : index) {
            if (!id.is_string()) continue;
            const auto row = db.getClassroomActivity(id); if (!row) continue;
            const auto task = nlohmann::json::parse(row->payload, nullptr, false);
            if (!task.is_object() || task.value("scopeId", "") != access.scopeId || task.value("requestId", "") != body.at("requestId")) continue;
            if (!task.value("manualScheduleReplan", false) || task.at("event") != event) throw std::invalid_argument("重复排课请求的内容不一致");
            return {{"ok", true}, {"plan", gangyi::studyPlanView(db)}, {"task", gangyi::agentView(db, access, id)}};
        }
    }
    const auto result = gangyi::studyPlanProposal(db, body, action);
    if (action == "confirm" || action == "cancel") {
        const auto row = db.getClassroomActivity(body.at("proposalId"));
        if (row && row->kind == "agent-change") {
            auto change = nlohmann::json::parse(row->payload);
            if (change.at("scopeId") != access.scopeId) throw std::invalid_argument("无权操作该课表候选");
            change["status"] = action == "confirm" ? "applied" : "undone";
            if (action == "confirm") change["after"] = db.profileMeta("learning-flow");
            else { change["undoneAt"] = nowIso8601(); change["undoFingerprint"] = gangyi::agentLearnerFingerprint(db, access); }
            gangyi::agentSaveChange(db, change);
        }
    }
    if (action != "replan") return result;
    auto view = result; view["task"] = gangyi::agentSubmit(db, access, event, gangyi::AgentSubmissionOrigin::manualScheduleReplan);
    const auto raw = db.profileMeta("learning-flow"); auto state = nlohmann::json::parse(raw);
    state["replanTaskId"] = view["task"]["id"];
    if (!db.compareProfileMeta("learning-flow", raw, state.dump())) throw std::invalid_argument("课表状态已变化，请刷新读取已提交的任务");
    view["plan"] = gangyi::studyPlanView(db);
    return view;
}

void recordInteraction(gangyi::Database& db, const std::string& kind, const nlohmann::json& payload,
                       const std::string& courseId, const std::string& conversationId) {
    gangyi::LearningInteraction item;
    item.kind = kind;
    item.payload = payload.dump();
    item.createdAt = nowIso8601();
    if (!courseId.empty()) item.courseId = courseId;
    if (!conversationId.empty()) item.conversationId = conversationId;
    if (!db.insert(item)) throw std::runtime_error("学习记录保存失败");
    if (kind == "course-visit" || kind == "lesson-visit") gangyi::rememberCurrentCourse(db, courseId);
}

}  // namespace gangyi::application
