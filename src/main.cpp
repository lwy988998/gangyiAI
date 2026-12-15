#include "agent_lessons.hpp"
#include "agent_preferences.hpp"
#include "ai_activity.hpp"
#include "application/learning_actions.hpp"
#include "config.hpp"
#include "http/routes.hpp"
#include "http/shutdown.hpp"
#include "http/sockets.hpp"
#include "version.hpp"

#include <filesystem>
#include <iostream>

int main() {
    const auto config = gangyi::Config::from_environment();
    gangyi::Database db;
    // 自动创建数据库所在目录（首次部署时 data/ 可能不存在，避免 sqlite 打开失败）
    try {
        const std::filesystem::path dbPath = std::filesystem::u8path(config.database_path);
        if (dbPath.has_parent_path()) std::filesystem::create_directories(dbPath.parent_path());
    } catch (...) {}
    db.open(config.database_path);
    db.migrate();
    gangyi::AIActivity::configureUsage(config.database_path);
    const auto activityPath = std::filesystem::u8path(config.database_path).parent_path() / "ai-activity.json";
    const bool activityExists = std::filesystem::exists(activityPath);
    gangyi::AIActivity::configure(activityPath.u8string());
    if (!activityExists && gangyi::agentView(db, gangyi::application::localAgentAccess(db)).value("paused", false)) gangyi::AIActivity::setPaused(true);
    gangyi::LearningAgent learningAgent(config.database_path);
    gangyi::registerAgentPreferenceTools(learningAgent);
    gangyi::registerAgentLessonTools(learningAgent);
    gangyi::http::App app;
    gangyi::http::Shutdown shutdown;
    gangyi::http::ClassroomSockets sockets(config.database_path);
    auto& requestGuard = app.get_middleware<gangyi::LocalRequestGuard>();
    requestGuard.port = config.port;
    // 访问路径可能包含用户填写的学习目标，避免将其写入信息级访问日志。
    app.loglevel(crow::LogLevel::Warning);

    gangyi::http::registerPageRoutes(app, db);
    gangyi::http::registerPersonalRoutes(app, config.database_path);
    gangyi::http::registerLearningRoutes(app, db, config.database_path);
    gangyi::http::registerPlanningRoutes(app, db, config.database_path);
    gangyi::http::registerAgentRoutes(app, config.database_path);
    gangyi::http::registerExamRoutes(app, config.database_path);
    gangyi::http::registerDeepCourseRoutes(app, config.database_path);
    gangyi::http::registerCourseRoutes(app, db, config.database_path);
    sockets.registerRoutes(app);
    gangyi::http::registerSystemRoutes(app, config, shutdown);

    const auto launchId = config.launch_session_id.empty() ? gangyi::application::nowIso8601() : config.launch_session_id;
    gangyi::agentSubmit(db, gangyi::application::localAgentAccess(db), {{"type", "startup"}, {"requestId", "startup-" + launchId},
        {"text", "读取真实学习情况，生成快速规划和深度课程各五条推荐，并自主决定需要准备的下一步。无记录时不推测掌握度。"}});
    learningAgent.start();
    // 画像由同一真实 AI 主控按学习事件更新，不再启动独立评分线程。
    std::cout << "gangyiAI " << gangyi::kVersion << " listening on " << config.host << ':' << config.port << '\n';
    app.bindaddr(config.host).port(config.port).multithreaded().run();
    gangyi::AIActivity::shutdown();
    learningAgent.stop();
    sockets.stop();
}
