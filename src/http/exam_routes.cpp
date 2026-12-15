#include "http/routes.hpp"
#include "application/learning_actions.hpp"
#include "exam_explanation.hpp"
#include "exam_sources.hpp"
#include "exam_page.hpp"

#include <stdexcept>

namespace gangyi::http {

namespace {

// 试卷接口统一声明 JSON 类型，便于客户端可靠解析响应。
std::string examRouteId(std::string id) {
    // 历史试卷标识含时间戳，浏览器会编码其中的冒号，Crow 保留路径捕获的编码。
    for (std::size_t offset = 0; (offset = id.find("%3", offset)) != std::string::npos; ++offset) {
        if (offset + 2 < id.size() && (id[offset + 2] == 'A' || id[offset + 2] == 'a')) id.replace(offset, 3, ":");
    }
    return id;
}

crow::response examJsonResponse(int status, const std::string& body) {
    crow::response response(status, body);
    response.set_header("Content-Type", "application/json; charset=utf-8");
    response.set_header("Cache-Control", "no-store");
    return response;
}

}  // namespace

void registerExamRoutes(App& app, const std::string& databasePath) {
    CROW_ROUTE(app, "/exam-explanations")([] {
        crow::response response(gangyi::renderExamExplanationPage());
        response.set_header("Content-Type", "text/html; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    });
    CROW_ROUTE(app, "/api/exam-explanations")([databasePath](const crow::request&) {
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examExplanationList(db).dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req) {
        try {
            gangyi::Database db; db.open(databasePath);
            const auto body = nlohmann::json::parse(req.body);
            auto session = gangyi::examExplanationCreate(db, body);
            if (session.value("status", "") != "recognizing" || !session.value("activeTaskId", "").empty() || !session.value("activeRequestId", "").empty())
                return examJsonResponse(200, session.dump());
            const auto requestId = "exam-recognize:" + session.at("id").get<std::string>();
            session = gangyi::examExplanationReserveTask(db, session.at("id").get<std::string>(), requestId, "recognizing", std::string{});
            if (!session.value("taskAccepted", true)) return examJsonResponse(200, session.dump());
            auto task = gangyi::agentSubmit(db, application::localAgentAccess(db), {{"type", "exam_explanation"}, {"action", "recognize"},
                {"examId", session.at("id")}, {"requestId", requestId},
                {"text", "识别本套高中试卷。"}});
            session = gangyi::examExplanationSetTask(db, session.at("id").get<std::string>(), task.value("id", ""), "recognizing", requestId);
            session["task"] = task;
            crow::response response(202, session.dump());
            response.set_header("Content-Type", "application/json; charset=utf-8");
            response.set_header("Cache-Control", "no-store");
            return response;
        } catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
          catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>").methods(crow::HTTPMethod::GET)([databasePath](const crow::request&, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examExplanationView(db, id).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(404, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>").methods(crow::HTTPMethod::PATCH)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examExplanationUpdate(db, id, nlohmann::json::parse(req.body)).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/recognition-retries").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try {
            gangyi::Database db; db.open(databasePath);
            const auto body = nlohmann::json::parse(req.body);
            if (!body.contains("requestId") || !body.at("requestId").is_string())
                throw std::invalid_argument("重试请求标识无效");
            const auto requestId = body.at("requestId").get<std::string>();
            auto session = gangyi::examExplanationRetryRecognition(db, id, requestId);
            if (!session.value("taskAccepted", false))
                return examJsonResponse(200, nlohmann::json{{"session", session}, {"duplicate", true}}.dump());
            try {
                const auto task = gangyi::agentSubmit(db, application::localAgentAccess(db), {{"type", "exam_explanation"},
                    {"action", "recognize"}, {"examId", id}, {"requestId", requestId}, {"text", "继续识别未完成的试卷页面。"}});
                session = gangyi::examExplanationSetTask(db, id, task.value("id", ""), "recognizing", requestId);
                return examJsonResponse(202, nlohmann::json{{"session", session}, {"task", task}, {"duplicate", false}}.dump());
            } catch (...) {
                gangyi::examExplanationFailTask(db, id, requestId);
                throw;
            }
        } catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
          catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/sources").methods(crow::HTTPMethod::GET)([databasePath](const crow::request&, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examExplanationSources(db, id).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(404, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/source-snapshots").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try {
            const auto body = nlohmann::json::parse(req.body);
            if (!body.contains("url") || !body.at("url").is_string()) throw std::invalid_argument("来源地址无效");
            gangyi::Database db; db.open(databasePath);
            return examJsonResponse(200, gangyi::examSourceRead(db, id, body.at("url").get<std::string>()).dump());
        } catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
          catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/source-snapshots/<string>").methods(crow::HTTPMethod::GET)([databasePath](const crow::request&, const std::string& routeId, const std::string& routeSnapshotId) {
        const auto id = examRouteId(routeId);
        const auto snapshotId = examRouteId(routeSnapshotId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examSourceSnapshot(db, id, snapshotId).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(404, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/source-confirmations").methods(crow::HTTPMethod::GET)([databasePath](const crow::request&, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examSourceConfirmations(db, id).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(404, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/source-confirmations").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examSourceConfirm(db, id, nlohmann::json::parse(req.body)).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/source-revocations").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); return examJsonResponse(200, gangyi::examSourceRevoke(db, id, nlohmann::json::parse(req.body)).dump()); }
        catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
        catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/messages").methods(crow::HTTPMethod::POST)([databasePath](const crow::request& req, const std::string& routeId) {
        const auto id = examRouteId(routeId);
        try {
            gangyi::Database db; db.open(databasePath);
            const auto body = nlohmann::json::parse(req.body);
            const auto appended = gangyi::examExplanationAppendUserMessage(db, id, body);
            if (appended.value("duplicate", false)) {
                if (!appended.value("activeTaskId", "").empty())
                    return examJsonResponse(202, nlohmann::json{{"chat", appended}, {"task", application::localAgentView(db, appended.at("activeTaskId").get<std::string>())}, {"duplicate", true}}.dump());
                return examJsonResponse(200, nlohmann::json{{"chat", appended}, {"duplicate", true}}.dump());
            }
            const auto oldTask = appended.value("previousTaskId", "");
            if (!oldTask.empty()) try { gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "cancel"}, {"taskId", oldTask}}); } catch (...) {}
            const auto requestId = body.at("requestId").get<std::string>();
            const auto reserved = gangyi::examExplanationReserveTask(db, id, requestId, "ready", requestId);
            if (!reserved.value("taskAccepted", false)) return examJsonResponse(409, nlohmann::json{{"error", "这条学习请求已被后续消息接替，请继续发送当前问题。"}}.dump());
            const auto task = gangyi::agentSubmit(db, application::localAgentAccess(db), {{"type", "exam_explanation"}, {"action", "chat"},
                {"examId", id}, {"requestId", requestId}, {"text", body.at("text")}});
            const auto session = gangyi::examExplanationSetTask(db, id, task.value("id", ""), "ready", requestId);
            if (!session.value("taskAccepted", false) && session.value("latestRequestId", "") != requestId)
                try { gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "cancel"}, {"taskId", task.value("id", "")}}); } catch (...) {}
            return examJsonResponse(202, nlohmann::json{{"chat", session}, {"task", task}, {"duplicate", false}}.dump());
        } catch (const std::invalid_argument& error) { return examJsonResponse(400, nlohmann::json{{"error", error.what()}}.dump()); }
          catch (const std::exception& error) { return examJsonResponse(409, nlohmann::json{{"error", error.what()}}.dump()); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/pages/<int>")([databasePath](const crow::request&, const std::string& routeId, int index) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); const auto image = gangyi::examExplanationPage(db, id, index); crow::response response(image.second); response.set_header("Content-Type", image.first); response.set_header("X-Content-Type-Options", "nosniff"); response.set_header("Cache-Control", "private, max-age=86400"); return response; }
        catch (const std::exception&) { return crow::response(404, "试卷页面不存在"); }
    });
    CROW_ROUTE(app, "/api/exam-explanations/<string>/files/<int>")([databasePath](const crow::request&, const std::string& routeId, int index) {
        const auto id = examRouteId(routeId);
        try { gangyi::Database db; db.open(databasePath); const auto file = gangyi::examExplanationFile(db, id, index); crow::response response(file.second); response.set_header("Content-Type", file.first); response.set_header("X-Content-Type-Options", "nosniff"); response.set_header("Content-Disposition", "inline"); response.set_header("Cache-Control", "private, max-age=86400"); return response; }
        catch (const std::exception&) { return crow::response(404, "试卷原始文件不存在"); }
    });
}

}  // namespace gangyi::http
