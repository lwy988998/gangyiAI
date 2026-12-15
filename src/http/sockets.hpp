#pragma once

#include "http/routes.hpp"

#include <functional>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace gangyi::http {

class ClassroomSockets {
public:
    explicit ClassroomSockets(const std::string& databasePath) : databasePath_(databasePath) {}
    ~ClassroomSockets() { stop(); }
    void registerRoutes(App& app);
    void stop();

private:
    using Connection = crow::websocket::connection;
    struct Session;
    using Handle = std::shared_ptr<Session>;

    Handle find(Connection& connection);
    void close(Connection& connection);
    void ask(const Handle& state, const std::string& message, bool classroom);
    void subscribe(const Handle& state, const std::string& message);
    void launch(const Handle& state, std::function<void()> work);

    const std::string databasePath_;
    std::mutex mutex_;
    bool stopping_ = false;
    std::unordered_map<Connection*, Handle> sessions_;
    std::list<std::future<void>> workers_;
};

}  // namespace gangyi::http
