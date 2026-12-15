#include "http/routes.hpp"
#include "application/learning_actions.hpp"
#include "agent_lessons.hpp"
#include "agent_preferences.hpp"
#include "ai_activity.hpp"

#include <stdexcept>

namespace gangyi::http {

void registerAgentRoutes(App& app, const std::string& databasePath) {
    CROW_ROUTE(app, "/api/home/recommendations")([databasePath](const crow::request&) {
        gangyi::Database connection; connection.open(databasePath);
        auto current = gangyi::agentRecommendationView(connection, application::localAgentAccess(connection));
        if (current.empty()) current = nlohmann::json{{"status", "pending"}, {"items", {{"lite", nlohmann::json::array()}, {"deep", nlohmann::json::array()}}}, {"message", "等待真实 AI 完成启动推荐"}};
        crow::response response(current.dump());
        response.set_header("Content-Type", "application/json; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    CROW_ROUTE(app, "/api/ai-activity")([databasePath] {
        try {
            gangyi::Database connection; connection.open(databasePath);
            crow::response response(gangyi::agentActivityView(connection, application::localAgentAccess(connection)).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8");
            response.set_header("Cache-Control", "no-store"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/ai-activity/control").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            const auto body = nlohmann::json::parse(req.body); const auto command = body.value("command", "");
            if (command != "pause" && command != "resume") throw std::invalid_argument("全软件 AI 控制指令无效");
            if (command == "pause") gangyi::AIActivity::setPaused(true);
            gangyi::Database connection; connection.open(databasePath); const auto access = application::localAgentAccess(connection);
            if (command == "resume") {
                gangyi::agentResumeGlobalTasks(connection, access);
                // 兼容升级前用户暂停的当前任务；历史已结束任务不重新发起。
                const auto current = gangyi::agentView(connection, access);
                if (current.contains("id") && (current.value("scopePaused", false) || current.value("status", "") == "paused") &&
                    (current.value("status", "") == "paused" || current.value("status", "") == "pending" || current.value("status", "") == "running"))
                    gangyi::agentControl(connection, access, {{"command", "resume"}, {"taskId", current.at("id")}});
                gangyi::AIActivity::setPaused(false);
            }
            crow::response response(gangyi::agentActivityView(connection, access).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learning-agent/events").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            const auto value = gangyi::agentSubmit(connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body));
            crow::response response(202, value.dump()); response.set_header("Content-Type", "application/json; charset=utf-8");
            response.set_header("Cache-Control", "no-store"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learning-agent")([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            int afterSeq = 0;
            if (const auto* raw = req.url_params.get("afterSeq")) {
                const std::string value(raw);
                if (value.empty() || value.size() > 9 || value.find_first_not_of("0123456789") != std::string::npos)
                    return crow::response(400, "任务事件序号无效");
                afterSeq = std::stoi(value);
            }
            auto value = application::localAgentView(connection, req.url_params.get("taskId") ? req.url_params.get("taskId") : "", afterSeq);
            value["adjustments"] = value.value("changeHistory", nlohmann::json::array());
            crow::response response(value.dump()); response.set_header("Content-Type", "application/json; charset=utf-8");
            response.set_header("Cache-Control", "no-store"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/learning-agent/control").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            crow::response response(gangyi::agentControl(connection, application::localAgentAccess(connection), nlohmann::json::parse(req.body)).dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });

    CROW_ROUTE(app, "/api/learning-agent/lesson")([databasePath](const crow::request& req) {
        try {
            gangyi::Database connection; connection.open(databasePath);
            crow::response response(gangyi::agentLessonView(connection, application::localAgentAccess(connection),
                req.url_params.get("lessonId") ? req.url_params.get("lessonId") : "").dump());
            response.set_header("Content-Type", "application/json; charset=utf-8"); return response;
        } catch (const std::exception& error) { return crow::response(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
}

}  // namespace gangyi::http
