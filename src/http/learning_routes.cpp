#include "http/routes.hpp"
#include "application/course_access.hpp"
#include "application/learning_actions.hpp"
#include "http/request.hpp"
#include "agent_curriculum.hpp"
#include "agent_lessons.hpp"
#include "classroom_service.hpp"
#include "progress_service.hpp"

#include <atomic>
#include <chrono>
#include <optional>
#include <stdexcept>

namespace gangyi::http {

void registerLearningRoutes(App& app, Database& db, const std::string& databasePath) {
    CROW_ROUTE(app, "/api/learn/next").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database db; db.open(databasePath); auto event = nlohmann::json::parse(req.body);
            event["type"] = "prepare_next"; event["navigate"] = true;
            if (!event.contains("requestId")) event["requestId"] = "next-" + application::nowIso8601();
            if (!event.contains("text")) event["text"] = "依据全部活跃课程与最新实际反馈决定下一课，完整备课并保存后进入。";
            return crow::response(202, gangyi::agentSubmit(db, application::localAgentAccess(db), event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learn/next/<string>")([databasePath](const crow::request&, const std::string& id) {
        try { gangyi::Database db; db.open(databasePath); auto task = application::localAgentView(db, id);
            if (task.contains("lesson")) task["href"] = task["lesson"]["href"];
            return crow::response(200, task.dump());
        } catch (const std::exception& error) { return crow::response(404, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learn/next/<string>/cancel").methods(crow::HTTPMethod::POST)([databasePath](const crow::request&, const std::string& id) {
        try { gangyi::Database db; db.open(databasePath);
            return crow::response(202, gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "cancel"}, {"taskId", id}}).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learn/next/<string>/retry").methods(crow::HTTPMethod::POST)([databasePath](const crow::request&, const std::string& id) {
        try { gangyi::Database db; db.open(databasePath);
            return crow::response(202, gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "retry"}, {"taskId", id}}).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    // GET /api/learn —— 已准备课堂直接读取提交的内容。
    CROW_ROUTE(app, "/api/learn")([&db](const crow::request& req) {
        try {
            const auto scope = questionRequestBody(req); const auto access = application::localAgentAccess(db);
            if (scope.contains("lessonId")) return crow::response(200, gangyi::agentLessonView(db, access, scope.at("lessonId")).dump());
            const auto saved = gangyi::agentLegacyLesson(db, access, scope);
            if (saved.empty()) return crow::response(409, nlohmann::json{{"status", "unprepared"}, {"error", "请先让 AI 准备课堂。"}, {"href", "/agent-prepare.html?courseId=" + queryValue(scope.at("courseId").get<std::string>())}}.dump());
            return crow::response(200, gangyi::agentLessonView(db, access, saved.at("lessonId")).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    // 学习页进度接口：页面已经恢复，步骤和完成状态也必须能稳定保存。
    CROW_ROUTE(app, "/api/learning-step-progress")([&db](const crow::request& req) {
        const std::string courseId = req.url_params.get("courseId") ? req.url_params.get("courseId") : "";
        if (!application::isActiveOrUnspecified(db, courseId)) {
            return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
        }
        int phaseIndex = 0;
        try { if (req.url_params.get("phaseIndex")) phaseIndex = std::stoi(req.url_params.get("phaseIndex")); } catch (...) {}
        nlohmann::json items = nlohmann::json::array();
        for (const auto& item : db.listLearningStepProgress()) {
            if (item.courseId.value_or("") == courseId && item.phaseIndex == phaseIndex) {
                items.push_back({{"stepIndex", item.stepIndex}, {"stepTitle", item.stepTitle}, {"status", item.status}});
            }
        }
        return crow::response(200, nlohmann::json{{"ok", true}, {"items", items}}.dump());
    });

    CROW_ROUTE(app, "/api/learning-step-progress").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            auto body = nlohmann::json::parse(req.body);
            const std::string courseId = body.value("courseId", "");
            const std::string anonymousId = requestAnonymousId(req, &body);
            if (!application::isActiveOrUnspecified(db, courseId)) {
                return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
            }
            const auto course = courseId.empty() ? std::optional<gangyi::Course>{} : db.getCourse(courseId);
            const int phaseIndex = body.value("phaseIndex", 0);
            const int stepIndex = body.value("stepIndex", 0);
            const auto old = db.findLearningStepProgress(courseId, phaseIndex, stepIndex);
            gangyi::LearningStepProgress item;
            item.id = old ? old->id : "step-" + courseId + "-" + std::to_string(phaseIndex) + "-" + std::to_string(stepIndex);
            item.courseId = courseId.empty() ? std::nullopt : std::optional<std::string>(courseId);
            item.anonymousId = anonymousId.empty() ? std::nullopt : std::optional<std::string>(anonymousId);
            item.goal = body.value("goal", course ? course->goal : "");
            item.mode = body.value("mode", course ? course->mode : "deep");
            item.phaseIndex = phaseIndex;
            item.phaseName = body.value("phaseName", "当前阶段");
            item.stepIndex = stepIndex;
            item.stepTitle = body.value("stepTitle", "学习步骤");
            item.status = gangyi::normalizeStepStatus(body.value("status", "unset"));
            const bool saved = old ? db.update(item) : db.insert(item);
            if (saved) application::recordInteraction(db, "step", {{"topic", item.stepTitle}, {"state", item.status}}, courseId);
            const auto progress = saved ? gangyi::recomputeCourseProgress(db, courseId, anonymousId, item.goal)
                                        : std::optional<nlohmann::json>{};
            return crow::response(saved ? 200 : 400, nlohmann::json{{"ok", saved},
                {"progress", progress ? *progress : nlohmann::json::object()}}.dump());
        } catch (...) {
            return crow::response(400, nlohmann::json{{"ok", false}, {"error", "请求内容格式不正确。"}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/learn/progress").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body); const auto access = application::localAgentAccess(db);
            const auto saved = body.contains("lessonId") ? nlohmann::json{{"lessonId", body.at("lessonId")}} : gangyi::agentLegacyLesson(db, access, body);
            if (saved.empty()) throw std::invalid_argument("课堂尚未准备好");
            const auto event = nlohmann::json{{"type", "lesson_finish_request"}, {"courseId", body.at("courseId")}, {"lessonId", saved.at("lessonId")},
                {"requestId", body.value("requestId", "finish-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))},
                {"text", "我希望结束或更新本课，请按实际互动决定完成情况，不使用固定通过率。"}};
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/ask").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body);
            static std::atomic_uint64_t sequence{0};
            auto event = body; event["type"] = "chat"; event["text"] = body.value("question", body.value("text", ""));
            event["requestId"] = body.value("requestId", "chat-" + application::nowIso8601() + "-" + std::to_string(++sequence));
            return crow::response(202, gangyi::agentSubmit(db, application::localAgentAccess(db), event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    // 追问入口只读取已有内容，不用固定建议替代 AI 教学。
    CROW_ROUTE(app, "/api/ask/suggestions").methods(crow::HTTPMethod::POST)([] {
        return crow::response(200, nlohmann::json{{"ok", true}, {"suggestions", nlohmann::json::array()}}.dump());
    });

    // 课堂内上下文对话：问题必须携带当前课程目标、阶段和主题，避免退化为全局闲聊。
    CROW_ROUTE(app, "/api/learning-chat").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body);
            static std::atomic_uint64_t sequence{0};
            auto event = body; event["type"] = "chat"; event["text"] = body.value("question", body.value("text", ""));
            event["requestId"] = body.value("requestId", "chat-" + application::nowIso8601() + "-" + std::to_string(++sequence));
            return crow::response(202, gangyi::agentSubmit(db, application::localAgentAccess(db), event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/questions")([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath);
            return crow::response(200, gangyi::agentQuestionView(db, application::localAgentAccess(db), questionRequestBody(req)).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/classroom/question/skip").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["action"] = "skip"; if (!body.contains("question") && !body.contains("answer")) body["question"] = "我跳过这道题";
            const auto access = application::localAgentAccess(db); const auto event = gangyi::agentLegacyEvent(db, access, body);
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/start")([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath);
            return crow::response(200, gangyi::agentQuestionView(db, application::localAgentAccess(db), questionRequestBody(req)).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/submit").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);

            const auto access = application::localAgentAccess(db); const auto event = gangyi::agentLegacyEvent(db, access, body);
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/skip").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["type"] = "feedback"; body["text"] = "我跳过当前课堂，请据此调整下一步。";
            static std::atomic_uint64_t sequence{0}; body["requestId"] = body.value("requestId", "skip-lesson-" + application::nowIso8601() + "-" + std::to_string(++sequence));
            return crow::response(202, gangyi::agentSubmit(db, application::localAgentAccess(db), body).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/activity/skip").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["action"] = "skip"; if (!body.contains("question") && !body.contains("answer")) body["question"] = "我跳过这道题";
            const auto access = application::localAgentAccess(db); const auto event = gangyi::agentLegacyEvent(db, access, body);
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/state")([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto access = application::localAgentAccess(db); const auto scope = questionRequestBody(req);
            const auto resolved = scope.contains("lessonId") ? nlohmann::json{{"lessonId", scope.at("lessonId")}} : gangyi::agentLegacyLesson(db, access, scope);
            if (resolved.empty()) throw std::invalid_argument("课堂尚未准备好，请先让 AI 备课");
            return crow::response(200, gangyi::agentLessonView(db, access, resolved.at("lessonId")).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/hint").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["action"] = "hint"; if (!body.contains("question") && !body.contains("answer")) body["question"] = "请给我一点提示，不要直接展示答案。";
            const auto access = application::localAgentAccess(db); const auto event = gangyi::agentLegacyEvent(db, access, body);
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/remedial")([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto access = application::localAgentAccess(db); const auto scope = questionRequestBody(req);
            const auto resolved = scope.contains("lessonId") ? nlohmann::json{{"lessonId", scope.at("lessonId")}} : gangyi::agentLegacyLesson(db, access, scope);
            if (resolved.empty()) throw std::invalid_argument("课堂尚未准备好，请先让 AI 备课");
            return crow::response(200, gangyi::agentLessonView(db, access, resolved.at("lessonId")).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/review/submit").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["kind"] = "review";
            return crow::response(202, application::submitClassroomBatch(db, application::localAgentAccess(db), body).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/reviews")([&db](const crow::request& req) {
        const std::string courseId = req.url_params.get("courseId") ? req.url_params.get("courseId") : "";
        if (!application::isActiveOrUnspecified(db, courseId)) return crow::response(404, "{}");
        try { return crow::response(200, nlohmann::json{{"items", gangyi::dueReviews(db, courseId, application::todayDate())}}.dump()); }
        catch (...) { return crow::response(503, "{}"); }
    });

    CROW_ROUTE(app, "/api/classroom/finish").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body);
            const auto access = application::localAgentAccess(db); const auto saved = body.contains("lessonId") ? nlohmann::json{{"lessonId", body.at("lessonId")}} : gangyi::agentLegacyLesson(db, access, body);
            if (saved.empty()) throw std::invalid_argument("课堂尚未准备好");
            static std::atomic_uint64_t sequence{0};
            const auto event = nlohmann::json{{"type", "lesson_finish_request"}, {"courseId", body.at("courseId")}, {"lessonId", saved.at("lessonId")},
                {"requestId", body.value("requestId", "finish-" + application::nowIso8601() + "-" + std::to_string(++sequence))},
                {"text", "我想结束本课。请根据我的实际记录判断是否完成、需要怎样复习或补充，不使用固定通过率。"}};
            return crow::response(202, gangyi::agentSubmit(db, access, event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/classroom/dialogue")([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto scope = questionRequestBody(req);
            const auto view = gangyi::agentQuestionView(db, application::localAgentAccess(db), scope);
            for (const auto& question : view.at("questions")) if (question.value("index", -1) == scope.value("index", 0))
                return crow::response(200, nlohmann::json{{"question", question}, {"turns", question.at("dialog")}, {"lessonId", view.at("lessonId")},
                    {"taskId", question.value("taskId", "")}, {"version", question.at("sectionVersion")}}.dump());
            throw std::invalid_argument("本题不存在");
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/classroom/evaluation/retry").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body);
            return crow::response(202, gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "retry"}, {"taskId", body.at("taskId")}}).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learn/exposure").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body);
            return crow::response(200, gangyi::agentExposeTask(db, application::localAgentAccess(db), body).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/classroom/preparation")([databasePath](const crow::request&) {
        gangyi::Database db; db.open(databasePath);
        return crow::response(200, application::localAgentView(db).dump());
    });
    CROW_ROUTE(app, "/api/classroom/preparation/retry").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body.empty() ? "{}" : req.body);
            body["command"] = "retry"; return crow::response(202, gangyi::agentControl(db, application::localAgentAccess(db), body).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/quiz-attempts").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto body = nlohmann::json::parse(req.body);
            body["kind"] = "quiz";
            return crow::response(202, application::submitClassroomBatch(db, application::localAgentAccess(db), body).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
}

}  // namespace gangyi::http
