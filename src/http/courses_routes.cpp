#include "http/routes.hpp"
#include "application/course_access.hpp"
#include "application/learning_actions.hpp"
#include "application/course_topics.hpp"
#include "http/request.hpp"
#include "ai_client.hpp"
#include "classroom_service.hpp"
#include "course_service.hpp"
#include "deep_course.hpp"
#include "image_goal_analyzer.hpp"
#include "progress_service.hpp"

#include <atomic>
#include <crow/multipart.h>
#include <optional>
#include <stdexcept>

namespace gangyi::http {

void registerCourseRoutes(App& app, Database& db, const std::string& databasePath) {
    CROW_ROUTE(app, "/api/conversations/<string>")([&db](const crow::request&, std::string conversationId) {
        nlohmann::json messages = nlohmann::json::array();
        for (const auto& item : db.listInteractions()) {
            if (item.conversationId.value_or("") != conversationId ||
                (item.kind != "chat-user" && item.kind != "chat-assistant")) continue;
            const auto payload = nlohmann::json::parse(item.payload, nullptr, false);
            if (!payload.is_object()) continue;
            messages.push_back({{"role", item.kind == "chat-user" ? "user" : "assistant"},
                {"text", payload.value("text", "")}, {"createdAt", item.createdAt}});
        }
        return crow::response(200, nlohmann::json{{"messages", messages}}.dump());
    });

    CROW_ROUTE(app, "/api/conversations/<string>").methods(crow::HTTPMethod::DELETE)([&db](const crow::request&, std::string conversationId) {
        db.deleteConversation(conversationId);
        return crow::response(200, nlohmann::json{{"ok", true}}.dump());
    });

    CROW_ROUTE(app, "/api/learning-interactions").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            const auto body = nlohmann::json::parse(req.body);
            const std::string courseId = body.value("courseId", "");
            const std::string kind = body.value("kind", "");
            const int phaseIndex = body.value("phaseIndex", 0);
            const int topicIndex = body.value("topicIndex", 0);
            if (courseId.empty() || !application::isActiveOrUnspecified(db, courseId) ||
                (kind != "practice" && kind != "review") || phaseIndex < 1 || topicIndex < 1)
                return crow::response(400, nlohmann::json{{"ok", false}, {"error", "学习记录参数无效"}}.dump());
            const auto session = db.findLearningSession(courseId, phaseIndex, topicIndex);
            if (!session) return crow::response(404, nlohmann::json{{"ok", false}, {"error", "微课尚未生成"}}.dump());
            const std::string state = body.value("state", std::string());
            if (state != "completed" && state != "reopened" && state != "too_hard" &&
                state != "too_easy" && state != "unsuitable")
                return crow::response(400, nlohmann::json{{"ok", false}, {"error", "反馈状态无效"}}.dump());
            application::recordInteraction(db, kind, {{"topic", session->topicTitle}, {"phaseIndex", phaseIndex},
                {"topicIndex", topicIndex}, {"state", state}}, courseId);
            return crow::response(200, nlohmann::json{{"ok", true}}.dump());
        } catch (...) { return crow::response(400, nlohmann::json{{"ok", false}, {"error", "学习记录保存失败"}}.dump()); }
    });

    CROW_ROUTE(app, "/api/analyze-image-goal").methods(crow::HTTPMethod::POST)([](const crow::request& req) {
        try {
            if (req.get_header_value("Content-Type").find("multipart/form-data") == std::string::npos) {
                return crow::response(400, nlohmann::json{{"success", false}, {"message", "请上传图片文件"}}.dump());
            }
            crow::multipart::message form(req);
            const auto image = form.get_part_by_name("image");
            const std::string prompt = form.get_part_by_name("prompt").body;
            const std::string mode = form.get_part_by_name("mode").body == "lite" ? "lite" : "deep";
            const std::string mimeType = image.get_header_object("Content-Type").value;
            if (image.body.empty() || mimeType.rfind("image/", 0) != 0) {
                return crow::response(400, nlohmann::json{{"success", false}, {"goal", prompt}, {"mode", mode}, {"message", "请上传图片文件"}}.dump());
            }
            if (image.body.size() > 5 * 1024 * 1024) {
                return crow::response(413, nlohmann::json{{"success", false}, {"goal", prompt}, {"mode", mode}, {"message", "图片过大，请上传 5MB 以内的图片"}}.dump());
            }
            gangyi::AIClient ai;
            gangyi::ImageGoalAnalyzer analyzer(ai);
            const auto result = analyzer.analyze(prompt, mode, mimeType, image.body);
            return crow::response(200, nlohmann::json{{"success", true}, {"goal", result.goal}, {"summary", result.summary},
                {"keywords", result.keywords}, {"suggestedSearchQuery", result.suggestedSearchQuery}, {"mode", mode}}.dump());
        } catch (const gangyi::AIClientError& error) {
            return crow::response(200, nlohmann::json{{"success", false}, {"message", "图片识别未完成，请补充文字描述后重试"}, {"type", error.errorType}}.dump());
        } catch (...) {
            return crow::response(400, nlohmann::json{{"success", false}, {"message", "图片格式无法识别，请补充文字描述后重试"}}.dump());
        }
    });

    // POST /api/generate-plan —— 每门课程首次均由 AI 生成；课程保存后由快照负责复用。
    CROW_ROUTE(app, "/api/generate-plan").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); auto event = nlohmann::json::parse(req.body);
            if (!event.value("goal", nlohmann::json()).is_string() || event.at("goal").get<std::string>().empty())
                return crow::response(400, nlohmann::json{{"error", "请填写学习目标。"}}.dump());
            event["type"] = "plan_course"; event["text"] = "按我的目标规划并保存课程，阶段及题量由你决定：" + event.at("goal").get<std::string>();
            static std::atomic_uint64_t sequence{0};
            if (!event.contains("requestId")) event["requestId"] = "plan-" + application::nowIso8601() + "-" + std::to_string(++sequence);
            return crow::response(202, gangyi::agentSubmit(db, application::localAgentAccess(db), event).dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    // POST /api/courses —— 保存课程 + 快照（质量门禁 + 脱敏 + upsert）
    CROW_ROUTE(app, "/api/courses").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try { gangyi::Database db; db.open(databasePath); const auto body = nlohmann::json::parse(req.body); const auto task = application::localAgentView(db, body.at("taskId"));
            if (task.at("status") != "ready" || !task.contains("course")) throw std::invalid_argument("课程尚未由主控完整保存");
            return crow::response(200, nlohmann::json{{"ok", true}, {"courseId", task.at("course").at("id")}, {"href", task.at("course").at("href")}}.dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    // GET /api/courses —— 按身份列出课程（历史课堂 / 我的课程用）
    CROW_ROUTE(app, "/api/courses")([&db](const crow::request& req) {
        const char* anonymousId = req.url_params.get("anonymousId");
        const char* limitParam = req.url_params.get("limit");
        const char* offsetParam = req.url_params.get("offset");
        size_t limit = 50, offset = 0;
        try { if (limitParam) limit = static_cast<size_t>(std::stoi(limitParam)); } catch (...) {}
        try { if (offsetParam) offset = static_cast<size_t>(std::stoi(offsetParam)); } catch (...) {}
        if (limit < 1) limit = 1;
        if (limit > 100) limit = 100;
        try {
            const std::string safeAnonymousId = anonymousId ? anonymousId : "";
            const auto courses = gangyi::listCoursesForIdentity(db, "", "", limit, offset);
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& c : courses) {
                std::string href = "/plan?courseId=" + c.id;
                if (anonymousId) href += "&anonymousId=" + std::string(anonymousId);
                arr.push_back({{"id", c.id}, {"goal", c.goal}, {"mode", c.mode}, {"title", c.title},
                    {"pedagogy", gangyi::deepCourseEnabled(db, c.id) ? "deep-v1" : "quick"},
                    {"summary", c.summary ? nlohmann::json(*c.summary) : nlohmann::json(nullptr)},
                    {"createdAt", c.createdAt}, {"updatedAt", c.updatedAt}, {"href", href}});
            }
            nlohmann::json current = nullptr;
            if (const auto course = gangyi::currentCourseForIdentity(db))
                current = {{"id", course->id}, {"title", course->title}, {"href", "/plan?courseId=" + course->id}};
            return crow::response(200, nlohmann::json{{"courses", arr}, {"currentCourse", current}}.dump());
        } catch (...) {
            return crow::response(200, nlohmann::json{{"courses", nlohmann::json::array()}}.dump());
        }
    });

    // GET /api/courses/<courseId> —— 恢复课程 + 最新快照
    CROW_ROUTE(app, "/api/courses/<string>")([&db](const crow::request& req, std::string courseId) {
        try {
            const auto found = gangyi::getCourseWithSnapshot(db, courseId);
            if (!found || !application::isActiveCourse(found->course)) {
                return crow::response(404, nlohmann::json{{"error", "课程不存在或无权访问。"}}.dump());
            }
            const nlohmann::json course = {{"id", found->course.id}, {"goal", found->course.goal},
                {"mode", found->course.mode}, {"title", found->course.title},
                {"pedagogy", gangyi::deepCourseEnabled(db, courseId) ? "deep-v1" : "quick"},
                {"summary", found->course.summary ? nlohmann::json(*found->course.summary) : nlohmann::json(nullptr)},
                {"source", found->course.source},
                {"createdAt", found->course.createdAt}, {"updatedAt", found->course.updatedAt}};
            nlohmann::json cards = nlohmann::json::array();
            application::forEachTopic(found->payload, [&](int phaseIndex, int topicIndex, const std::string&) {
                const auto saved = db.findLearningCardProgress(courseId, phaseIndex, topicIndex);
                cards.push_back({{"phaseIndex", phaseIndex}, {"topicIndex", topicIndex},
                    {"status", saved ? saved->status : "not_started"}});
            });
            return crow::response(200, nlohmann::json{{"course", course},
                {"snapshot", {{"payload", gangyi::publicCoursePayload(found->payload)}}}, {"cards", cards}}.dump());
        } catch (...) {
            return crow::response(500, nlohmann::json{{"error", "课程读取失败，请稍后重试。"}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/my-courses/<string>").methods(crow::HTTPMethod::DELETE)([&db](const crow::request&, std::string courseId) {
        if (!gangyi::deleteCourseForIdentity(db, courseId, "", "")) {
            return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
        }
        return crow::response(200, nlohmann::json{{"ok", true}}.dump());
    });

    // ---- 阶段 B：学习体验 API ----

    // 阶段页仍使用任务进度，课程页仍使用总体进度与重置接口。
    // GET /api/task-progress —— 恢复阶段展开任务的三态进度。
    CROW_ROUTE(app, "/api/task-progress")([&db](const crow::request& req) {
        const char* courseId = req.url_params.get("courseId");
        const std::string anonymousId = requestAnonymousId(req);
        const char* goal = req.url_params.get("goal");
        const char* mode = req.url_params.get("mode");
        const char* phaseIndex = req.url_params.get("phaseIndex");
        if (!application::isActiveOrUnspecified(db, courseId ? courseId : "")) {
            return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
        }
        int phase = 0;
        try { if (phaseIndex) phase = std::stoi(phaseIndex); } catch (...) {}
        nlohmann::json items = nlohmann::json::array();
        for (const auto& item : db.listTaskProgress()) {
            const bool sameCourse = courseId && *courseId && item.courseId.value_or("") == courseId;
            const bool sameAnonymous = (!courseId || !*courseId) && !anonymousId.empty() &&
                item.anonymousId.value_or("") == anonymousId && item.goal == (goal ? goal : "") &&
                item.mode.value_or("deep") == (mode && *mode ? mode : "deep");
            if ((sameCourse || sameAnonymous) && item.phaseIndex == phase) {
                items.push_back({{"taskIndex", item.taskIndex}, {"taskTitle", item.taskTitle}, {"status", item.status}});
            }
        }
        return crow::response(200, nlohmann::json{{"ok", true}, {"items", items}}.dump());
    });

    // POST /api/task-progress —— 阶段任务状态（写后自动重算）
    CROW_ROUTE(app, "/api/task-progress").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            auto body = nlohmann::json::parse(req.body);
            const std::string courseId = body.value("courseId", "");
            const std::string anonymousId = requestAnonymousId(req, &body);
            if (!application::isActiveOrUnspecified(db, courseId)) return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
            if (!anonymousId.empty()) body["anonymousId"] = anonymousId;
            auto result = gangyi::saveTaskProgress(db, body);
            if (!result.ok) {
                return crow::response(400, nlohmann::json{{"ok", false}, {"error", "请求内容格式不正确。"}}.dump());
            }
            if (body.contains("courseId") && body["courseId"].is_string() && !body["courseId"].get<std::string>().empty()) {
                gangyi::recomputeCourseProgress(db, body["courseId"].get<std::string>(),
                    body.value("anonymousId", ""), body.value("goal", ""));
            }
            return crow::response(200, nlohmann::json{{"ok", true}, {"item", result.item}}.dump());
        } catch (...) {
            return crow::response(400, nlohmann::json{{"ok", false}, {"error", "请求内容格式不正确。"}}.dump());
        }
    });

    // POST /api/course-progress —— 全量重算 / 断点记录
    CROW_ROUTE(app, "/api/course-progress").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try {
            auto body = nlohmann::json::parse(req.body);
            const std::string action = body.value("action", "recompute");
            const std::string courseId = body.value("courseId", "");
            const std::string anonymousId = requestAnonymousId(req, &body);
            if (!application::isActiveOrUnspecified(db, courseId)) return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
            if (!anonymousId.empty()) body["anonymousId"] = anonymousId;
            const std::string goal = body.value("goal", "");
            const std::string mode = body.value("mode", "deep");
            std::optional<nlohmann::json> progress;
            if (action == "reset") {
                progress = gangyi::resetCourseProgress(db, courseId, anonymousId, goal);
            } else {
                if (action == "lastVisited") {
                    gangyi::updateLastVisited(db, courseId, anonymousId, goal, mode, body);
                }
                progress = gangyi::recomputeCourseProgress(db, courseId, anonymousId, goal);
            }
            if (!progress) progress = nlohmann::json{{"overallPercent", 0}, {"completedCount", 0}, {"totalCount", 0}};
            if (action == "reset") db.markProfileDirty();
            return crow::response(200, nlohmann::json{{"ok", true}, {"progress", *progress}}.dump());
        } catch (...) {
            return crow::response(400, nlohmann::json{{"ok", false}, {"error", "请求内容格式不正确。"}}.dump());
        }
    });

    CROW_ROUTE(app, "/api/course-progress")([&db](const crow::request& req) {
        try {
            const char* courseId = req.url_params.get("courseId");
            const char* anonymousId = req.url_params.get("anonymousId");
            if (!courseId || !*courseId) return crow::response(400, nlohmann::json{{"ok", false}, {"error", "缺少课程编号。"}}.dump());
            if (!application::isActiveOrUnspecified(db, courseId)) return crow::response(404, nlohmann::json{{"ok", false}, {"error", "课程不存在或无权访问。"}}.dump());
            const auto progress = gangyi::recomputeCourseProgress(db, courseId, anonymousId ? anonymousId : "", "");
            return crow::response(200, nlohmann::json{{"ok", true}, {"progress", progress ? *progress : nlohmann::json::object()}}.dump());
        } catch (...) {
            return crow::response(500, nlohmann::json{{"ok", false}, {"error", "课程进度读取失败，请稍后重试。"}}.dump());
        }
    });

    // POST /api/phase-expansion —— 首次由 AI 生成并保存，后续复用课程快照。

    CROW_ROUTE(app, "/api/phase-expansion").methods(crow::HTTPMethod::POST)([&db](const crow::request& req) {
        try { const auto body = nlohmann::json::parse(req.body); const auto found = gangyi::getCourseWithSnapshot(db, body.at("courseId"));
            if (!found) throw std::invalid_argument("课程不存在");
            const int index = body.value("phaseIndex", 1) - 1; const auto outline = found->payload.value("courseStructure", nlohmann::json::array());
            if (index < 0 || index >= static_cast<int>(outline.size())) throw std::invalid_argument("阶段不存在");
            return crow::response(200, nlohmann::json{{"ok", true}, {"cached", true}, {"phase", outline.at(index)}, {"resources", found->payload.value("resources", nlohmann::json::array())}}.dump());
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
}

}  // namespace gangyi::http
