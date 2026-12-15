#include "http/routes.hpp"
#include "application/learning_actions.hpp"
#include "deep_course.hpp"

#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace gangyi::http {

namespace {

using SaveAction = decltype(&deepCourseSaveReadingPosition);

enum class ErrorFormat { Json, Text };

// 保留旧接口各自的大小限制和错误格式，组件草稿另有计时与版本冲突协议。
auto saveAction(const std::string& databasePath, SaveAction save, std::size_t maxBytes,
                const char* invalid, const char* unavailable, ErrorFormat format = ErrorFormat::Json,
                const char* oversized = nullptr) {
    return [=](const crow::request& req) {
        const auto failure = [format](int status, const char* message) {
            if (format == ErrorFormat::Text) return crow::response(status, message);
            return crow::response(status, nlohmann::json{{"error", message}}.dump());
        };
        if (req.body.size() > maxBytes) {
            if (oversized) return failure(413, oversized);
            return crow::response(413);
        }
        try {
            Database connection;
            connection.open(databasePath);
            const auto body = nlohmann::json::parse(req.body);
            crow::response response(save(connection, application::localAgentAccess(connection), body).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8");
            return response;
        } catch (const nlohmann::json::exception&) {
            return failure(400, invalid);
        } catch (const std::invalid_argument& error) {
            return failure(409, error.what());
        } catch (const std::exception&) {
            return failure(503, unavailable);
        }
    };
}

}  // namespace

void registerDeepCourseRoutes(App& app, const std::string& databasePath) {
    CROW_ROUTE(app, "/deep-course")([] {
        crow::response response(gangyi::renderDeepCoursePage());
        response.set_header("Content-Type", "text/html; charset=utf-8"); return response;
    });

    CROW_ROUTE(app, "/api/deep-course")([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            nlohmann::json scope = nlohmann::json::object();
            for (const auto* key : {"courseId", "lessonId", "topicId", "phaseIndex", "topicIndex"})
                if (const char* value = req.url_params.get(key)) scope[key] = value;
            crow::response response(gangyi::deepCourseView(connection, application::localAgentAccess(connection), scope).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); response.set_header("Cache-Control", "no-store"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/deep-course/reading-position").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseSaveReadingPosition, 1024, "阅读位置格式无效", "暂时无法保存阅读位置", ErrorFormat::Text));
    CROW_ROUTE(app, "/api/deep-course/undo").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseUndo, 2048, "撤销请求格式无效", "暂时无法撤销课件版本"));
    CROW_ROUTE(app, "/api/deep-course/handoff").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseContextHandoff, 4096, "交接请求格式无效", "暂时无法保存上下文交接摘要"));
    CROW_ROUTE(app, "/api/deep-course/pbl-milestone").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseSavePblMilestone, 8192, "PBL 里程碑请求格式无效", "暂时无法保存 PBL 里程碑"));
    CROW_ROUTE(app, "/api/deep-course/cast").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseSaveCast, 8192, "课堂角色阵容请求格式无效", "暂时无法保存课堂角色阵容"));
    CROW_ROUTE(app, "/api/deep-course/whiteboard-annotations").methods(crow::HTTPMethod::POST)(
        saveAction(databasePath, deepCourseSaveWhiteboardAnnotations, 262144, "白板标注请求格式无效", "暂时无法保存白板标注",
            ErrorFormat::Json, "白板标注数据过大"));
    CROW_ROUTE(app, "/api/deep-course/component-draft").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        if (req.body.size() > 160000) return crow::response(413, nlohmann::json{{"error", "组件草稿过大"}}.dump());
        using Clock = gangyi::ComponentDraftTiming::Clock;
        const auto started = Clock::now();
        std::optional<Clock::time_point> opened, writeFinished;
        gangyi::ComponentDraftTiming timing;
        const auto finish = [&](crow::response response) {
            const auto now = Clock::now();
            const auto ms = [](Clock::time_point from, Clock::time_point to) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count();
            };
            const auto total = ms(started, now);
            std::string metrics = "draft_total;dur=" + std::to_string(total)
                + ", draft_db_open;dur=" + std::to_string(ms(started, opened.value_or(now)));
            if (opened) metrics += ", draft_prepare;dur=" + std::to_string(ms(*opened, timing.waitBegan.value_or(now)));
            if (timing.waitBegan) metrics += ", draft_write_wait;dur=" + std::to_string(ms(*timing.waitBegan, timing.writeBegan.value_or(now)));
            if (timing.writeBegan) metrics += ", draft_write;dur=" + std::to_string(ms(*timing.writeBegan, writeFinished.value_or(now)));
            response.set_header("Server-Timing", metrics);
            // 客户端中止后也能从服务日志核对慢请求。只写固定阶段名、毫秒数和状态码。
            if (total >= 1000) std::cerr << ("[component-draft] status=" + std::to_string(response.code) + " " + metrics + "\n");
            return response;
        };
        try {
            gangyi::Database connection; connection.open(databasePath);
            opened = Clock::now();
            const auto body = nlohmann::json::parse(req.body);
            const auto draft = gangyi::deepCourseSaveComponentDraft(connection, application::localAgentAccess(connection), body, &timing);
            writeFinished = Clock::now();
            crow::response response(draft.dump());
            response.set_header("Content-Type", "application/json; charset=utf-8");
            return finish(std::move(response));
        } catch (const nlohmann::json::exception&) {
            return finish(crow::response(400, nlohmann::json{{"error", "组件草稿格式无效"}}.dump()));
        } catch (const std::invalid_argument& error) {
            return finish(crow::response(409, nlohmann::json{{"error", error.what()}}.dump()));
        } catch (const std::exception&) {
            // 数据库繁忙等临时故障不能伪装成多窗口版本冲突；不向页面泄露数据库内部信息。
            return finish(crow::response(503, nlohmann::json{{"error", "探索暂时无法保存，请稍后重试"}}.dump()));
        }
    });
    CROW_ROUTE(app, "/api/deep-course/start").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            crow::response response(202, gangyi::deepCourseStart(connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body)).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/deep-course/retry-media").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            crow::response response(202, gangyi::deepCourseRetryMedia(connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body)).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/deep-course/image")([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            const auto image = gangyi::deepCourseImage(connection, application::localAgentAccess(connection), req.url_params.get("lessonId") ? req.url_params.get("lessonId") : "", req.url_params.get("mediaId") ? req.url_params.get("mediaId") : "");
            crow::response response(image.second); response.set_header("Content-Type", image.first);
            response.set_header("X-Content-Type-Options", "nosniff"); response.set_header("Cache-Control", "private, max-age=86400"); return response;
        } catch (const std::exception&) { return crow::response(404, "图片尚未准备完成"); }
    });
}

}  // namespace gangyi::http
