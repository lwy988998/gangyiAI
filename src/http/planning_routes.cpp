#include "http/routes.hpp"
#include "application/course_access.hpp"
#include "application/learning_actions.hpp"
#include "agent_lessons.hpp"
#include "course_service.hpp"
#include "learning_flow.hpp"
#include "profile_service.hpp"

#include <atomic>
#include <stdexcept>

namespace gangyi::http {

void registerPlanningRoutes(App& app, Database& db, const std::string& databasePath) {
    CROW_ROUTE(app, "/api/classroom/week")([&db](const crow::request& req) {
        const std::string courseId = req.url_params.get("courseId") ? req.url_params.get("courseId") : "";
        const auto found = gangyi::getCourseWithSnapshot(db, courseId);
        if (!found || !application::isActiveCourse(found->course)) return crow::response(404, "{}");
        try {
            auto plan = gangyi::studyPlanView(db); auto entries = nlohmann::json::array();
            for (const auto& entry : plan["entries"]) if (entry.value("courseId", "") == courseId) entries.push_back(entry);
            plan["entries"] = entries; plan["sharedBudget"] = true;
            return crow::response(200, plan.dump());
        }
        catch (...) { return crow::response(503, nlohmann::json{{"error", "周计划读取失败"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/week/edit").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            auto body = nlohmann::json::parse(req.body);
            const std::string courseId = body.at("courseId").get<std::string>();
            if (!application::isActiveOrUnspecified(db, courseId)) return crow::response(404, "{}");
            auto all = gangyi::studyPlanView(db);
            if (body.contains("entries")) {
                auto merged = nlohmann::json::array();
                for (const auto& entry : all["entries"]) if (entry.value("courseId", "") != courseId) merged.push_back(entry);
                for (auto entry : body["entries"]) {
                    entry["courseId"] = courseId;
                    if (!entry.contains("taskId")) entry["taskId"] = "lesson:" + courseId + ":" +
                        std::to_string(entry.value("phaseIndex", 1)) + ":" + std::to_string(entry.value("topicIndex", 1));
                    merged.push_back(entry);
                }
                body["entries"] = merged;
            }
            return crow::response(200, gangyi::editStudyPlan(db, body).dump());
        } catch (const std::invalid_argument& error) {
            return crow::response(409, nlohmann::json{{"error", error.what()}}.dump());
        } catch (...) { return crow::response(400, nlohmann::json{{"error", "周计划保存失败"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/week/replan").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            auto body = nlohmann::json::parse(req.body);
            const std::string courseId = body.at("courseId").get<std::string>();
            const auto found = gangyi::getCourseWithSnapshot(db, courseId);
            if (!found || !application::isActiveCourse(found->course)) return crow::response(404, "{}");
            if (!body.contains("version")) body["version"] = gangyi::studyPlanView(db)["version"];
            if (body.contains("previewId")) body["proposalId"] = body["previewId"];
            if (body.contains("entries")) {
                auto all = gangyi::studyPlanView(db), merged = nlohmann::json::array();
                for (const auto& entry : all["entries"]) if (entry.value("courseId", "") != courseId) merged.push_back(entry);
                for (auto entry : body["entries"]) {
                    entry["courseId"] = courseId;
                    if (!entry.contains("taskId")) entry["taskId"] = "lesson:" + courseId + ":" +
                        std::to_string(entry.value("phaseIndex", 1)) + ":" + std::to_string(entry.value("topicIndex", 1));
                    merged.push_back(entry);
                }
                body["entries"] = merged;
            }
            return crow::response(200, application::studyPlanAgentAction(db, body, body.value("confirm", false) ? "confirm" : "replan").dump());
        } catch (const std::invalid_argument& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (...) { return crow::response(400, nlohmann::json{{"error", "重排失败"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/recent-courses")([&db] {
        nlohmann::json payload;
        db.readSnapshot([&] {
            payload = {{"courses", gangyi::recentCourses(db)},
                {"resume", gangyi::agentLastEnteredLesson(db, application::localAgentAccess(db))}};
        });
        crow::response response(200, payload.dump());
        response.set_header("Content-Type", "application/json; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    CROW_ROUTE(app, "/api/profile")([databasePath] {
        gangyi::Database db; db.open(databasePath);
        auto view = gangyi::profileView(db);
        const auto task = application::localAgentView(db);
        const auto state = task.value("status", "idle");
        const bool active = (state == "pending" || state == "running") && !task.value("paused", false);
        const auto error = state == "failed" ? task.value("error", "AI 已暂停，可保留结果后重试。") : std::string();
        view["updating"] = active; view["error"] = error; view["controllerStatus"] = state;
        view["abilityStatus"]["updating"] = active; view["abilityStatus"]["error"] = error;
        view["abilityStatus"]["status"] = active ? "updating" : error.empty() ? "ready" : "waiting";
        crow::response response(200, view.dump());
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    CROW_ROUTE(app, "/api/study-plan")([&db](const crow::request&) {
        crow::response response(200, gangyi::studyPlanView(db).dump()); response.set_header("Cache-Control", "no-store"); return response;
    });
    CROW_ROUTE(app, "/api/study-plan").methods(crow::HTTPMethod::PUT)([&db](const crow::request& req) {
        try { const auto body = nlohmann::json::parse(req.body); auto result = gangyi::editStudyPlan(db, body);
            static std::atomic_uint64_t sequence{0}; result["task"] = gangyi::agentSubmit(db, application::localAgentAccess(db), {{"type", "schedule_changed"}, {"requestId", body.value("requestId", "time-" + application::nowIso8601() + "-" + std::to_string(++sequence))}, {"text", "我已保存新的时间和手动安排，请结合最新设置决定后续教学。"}}); return crow::response(200, result.dump()); }
        catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/study-plan/draft").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try { return crow::response(200, gangyi::studyPlanDraft(db, nlohmann::json::parse(req.body)).dump()); }
        catch (...) { return crow::response(409, nlohmann::json{{"error", "编辑状态无效，请刷新"}}.dump()); }
    });
    CROW_ROUTE(app, "/api/study-plan/<string>").methods(crow::HTTPMethod::POST)([&db](const crow::request& req, const std::string& action) {
        try { return crow::response(200, application::studyPlanAgentAction(db, nlohmann::json::parse(req.body), action).dump()); }
        catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/home/next-step")([databasePath](const crow::request&) {
        gangyi::Database db; db.open(databasePath); auto task = application::localAgentView(db);
        if (task.value("status", "") == "ready" && task.contains("lesson")) task["next"] = task.at("lesson");
        return crow::response(200, task.dump());
    });
    CROW_ROUTE(app, "/api/courses/<string>/preview")([databasePath](const crow::request&, const std::string& course) {
        gangyi::Database db; db.open(databasePath);
        try {
            auto value = gangyi::coursePreviewView(db, course);
            if (value.value("status", "") == "pending") {
                const auto task = application::localAgentView(db); bool preparing = false;
                if (task.value("status", "") == "pending" || task.value("status", "") == "running") {
                    const auto row = db.getClassroomActivity(task.at("id"));
                    if (row && row->courseId == course) {
                        const auto saved = nlohmann::json::parse(row->payload);
                        preparing = saved.at("event").value("type", "") == "course_preview";
                    }
                }
                if (!preparing) { value["status"] = "waiting"; value["message"] = "路线说明等待 AI 更新，可按最新情况重新准备。"; }
            }
            crow::response response(200, value.dump()); response.set_header("Cache-Control", "no-store"); return response;
        }
        catch (...) { return crow::response(404, nlohmann::json{{"error", "课程不存在"}}.dump()); }
    });
    CROW_ROUTE(app, "/api/courses/<string>/preview").methods(crow::HTTPMethod::POST)([&db](const crow::request& req, const std::string& course) {
        try { const auto body = nlohmann::json::parse(req.body); static std::atomic_uint64_t sequence{0}; const auto task = gangyi::agentSubmit(db, application::localAgentAccess(db), {{"type", "course_preview"}, {"courseId", course}, {"requestId", body.value("requestId", "preview-" + application::nowIso8601() + "-" + std::to_string(++sequence))}, {"text", "请读取同一份最新大纲，调用 update_course_preview 保存你选择的课程路线说明。"}}); return crow::response(202, task.dump()); }
        catch (...) { return crow::response(409, nlohmann::json{{"error", "预览状态变化，请刷新"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/profile/radar-preferences")([&db] {
        crow::response response(200, gangyi::radarPreferences(db).dump());
        response.set_header("Content-Type", "application/json; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    });
    CROW_ROUTE(app, "/api/profile/radar-preferences").methods(crow::HTTPMethod::PUT)([&db](const crow::request& req) {
        try { return crow::response(200, gangyi::saveRadarPreferences(db, nlohmann::json::parse(req.body)).dump()); }
        catch (...) { return crow::response(400, nlohmann::json{{"error", "请选择九科中的六门不同学科，并指定有效的显示模式。"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/next-learning")([databasePath](const crow::request&) {
        gangyi::Database db; db.open(databasePath);
        const auto task = application::localAgentView(db);
        nlohmann::json result = {{"ok", true}, {"action", "waiting"}, {"reason", task.value("message", "等待 AI 根据实际表现准备下一步。")}};
        if (task.contains("lesson")) { result["action"] = "prepared"; result["href"] = task.at("lesson").at("href"); result["lesson"] = task.at("lesson"); }
        return crow::response(200, result.dump());
    });

    CROW_ROUTE(app, "/api/topic-mastery")([&db](const crow::request& req) {
        const std::string courseId = req.url_params.get("courseId") ? req.url_params.get("courseId") : "";
        if (courseId.empty() || !application::isActiveOrUnspecified(db, courseId))
            return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在"}}.dump());
        nlohmann::json topics = nlohmann::json::array();
        for (const auto& value : db.listTopicMastery()) if (value.courseId == courseId)
            topics.push_back({{"phaseIndex", value.phaseIndex}, {"topic", value.topic},
                {"score", value.score ? nlohmann::json(*value.score) : nlohmann::json(nullptr)},
                {"status", value.status}, {"rationale", value.rationale},
                {"weakPoints", nlohmann::json::parse(value.weakPoints, nullptr, false)},
                {"recommendation", value.recommendation}, {"evidenceCount", value.evidenceCount},
                {"evidenceIds", nlohmann::json::parse(value.evidenceIds, nullptr, false)},
                {"nextReviewAt", value.nextReviewAt}, {"version", value.version}, {"updatedAt", value.updatedAt}});
        return crow::response(200, nlohmann::json{{"ok", true}, {"topics", topics}}.dump());
    });

    CROW_ROUTE(app, "/api/profile/refresh").methods(crow::HTTPMethod::POST)([databasePath] {
        try {
            gangyi::Database connection; connection.open(databasePath); connection.markProfileDirty();
            static std::atomic_uint64_t sequence{0};
            const auto task = gangyi::agentSubmit(connection, application::localAgentAccess(connection), {{"type", "profile_update"},
                {"requestId", "profile-" + application::nowIso8601() + "-" + std::to_string(++sequence)},
                {"text", "读取真实原题、实际回答、提示经历和可靠评价，判断哪些学科与能力维度已具备证据，并给出评分、范围和不确定性。不采用固定题数门槛；缺证据时解释还需要了解什么，保留其他有效画像。"}});
            return crow::response(202, nlohmann::json{{"ok", true}, {"updating", true}, {"taskId", task.at("id")}}.dump());
        } catch (const std::exception&) { return crow::response(503, nlohmann::json{{"error", "画像更新未提交，原有结果保留。"}}.dump()); }
    });
}

}  // namespace gangyi::http
