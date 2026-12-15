#include "http/routes.hpp"
#include "http/shutdown.hpp"
#include "ai_activity.hpp"
#include "config.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <thread>

namespace gangyi::http {

namespace {

std::string content_type_for(const std::filesystem::path& path) {
    const auto extension = path.extension().string();
    if (extension == ".html") return "text/html; charset=utf-8";
    if (extension == ".css") return "text/css; charset=utf-8";
    if (extension == ".js" || extension == ".mjs") return "application/javascript; charset=utf-8";
    if (extension == ".json") return "application/json; charset=utf-8";
    if (extension == ".png") return "image/png";
    if (extension == ".jpg" || extension == ".jpeg") return "image/jpeg";
    if (extension == ".svg") return "image/svg+xml";
    if (extension == ".ico") return "image/x-icon";
    if (extension == ".woff2") return "font/woff2";
    if (extension == ".woff") return "font/woff";
    if (extension == ".ttf") return "font/ttf";
    return "application/octet-stream";
}

}  // namespace

void registerSystemRoutes(App& app, const Config& config, Shutdown& shutdown) {
    CROW_ROUTE(app, "/health")([] {
        crow::response response(nlohmann::json{{"status", "healthy"}}.dump());
        response.set_header("Content-Type", "application/json; charset=utf-8");
        return response;
    });

    CROW_ROUTE(app, "/<path>")([](const crow::request&, crow::response& response, std::string path) {
        const auto public_root = std::filesystem::weakly_canonical("public");
        const auto requested = std::filesystem::weakly_canonical(public_root / path);
        const auto root_text = public_root.generic_string();
        const auto requested_text = requested.generic_string();
        const bool is_under_public = requested_text == root_text ||
            (requested_text.rfind(root_text, 0) == 0 &&
             requested_text[root_text.size()] == '/');
        if (!is_under_public || !std::filesystem::is_regular_file(requested)) {
            response.code = 404;
            response.end("Not found");
            return;
        }

        std::ifstream file(requested, std::ios::binary);
        std::ostringstream body;
        body << file.rdbuf();
        response.set_header("Content-Type", content_type_for(requested));
        // 脚本与样式升级后必须立即生效，避免 WebView 继续运行旧版聊天界面。
        const auto extension = requested.extension().string();
        if (extension == ".js" || extension == ".css")
            response.set_header("Cache-Control", "no-store, max-age=0");
        response.code = 200;
        response.end(body.str());
    });

    if (!config.local_control_token.empty() && config.host == "127.0.0.1") {
        app.route_dynamic("/internal/shutdown")
            .methods(crow::HTTPMethod::POST)
            ([&app, &shutdown, token = config.local_control_token](const crow::request& req) {
                if (req.get_header_value("X-Gangyi-Control-Token") != token) {
                    return crow::response(403, nlohmann::json{{"ok", false}}.dump());
                }
                shutdown.request(app);
                return crow::response(200, nlohmann::json{{"ok", true}}.dump());
            });
    }
}

}  // namespace gangyi::http
