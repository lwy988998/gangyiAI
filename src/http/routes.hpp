#pragma once

#include "local_request_guard.hpp"

#include <string>

// Windows 头文件的同名宏会遮蔽 HTTPMethod::DELETE。
#ifdef DELETE
#undef DELETE
#endif

namespace gangyi {
struct Config;
class Database;
}

namespace gangyi::http {

using App = crow::App<LocalRequestGuard>;
class Shutdown;

// 共享数据库由入口持有。独立连接的处理器按值捕获路径，不依赖注册函数的栈帧。
void registerPageRoutes(App& app, Database& db);
void registerPersonalRoutes(App& app, const std::string& databasePath);
void registerLearningRoutes(App& app, Database& db, const std::string& databasePath);
void registerPlanningRoutes(App& app, Database& db, const std::string& databasePath);
void registerAgentRoutes(App& app, const std::string& databasePath);
void registerExamRoutes(App& app, const std::string& databasePath);
void registerDeepCourseRoutes(App& app, const std::string& databasePath);
void registerCourseRoutes(App& app, Database& db, const std::string& databasePath);
void registerSystemRoutes(App& app, const Config& config, Shutdown& shutdown);

}  // namespace gangyi::http
