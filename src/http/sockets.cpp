#include "http/sockets.hpp"
#include "application/learning_actions.hpp"
#include "agent_curriculum.hpp"

#include <atomic>
#include <chrono>
#include <system_error>
#include <thread>
#include <utility>

namespace gangyi::http {

struct ClassroomSockets::Session {
    std::mutex mutex;
    Connection* connection = nullptr;
    std::atomic<bool> cancelled{false};
    std::atomic<bool> busy{false};
    std::atomic<bool> stopRequested{false};
    std::string taskId;

    void send(const nlohmann::json& event) {
        std::lock_guard<std::mutex> guard(mutex);
        if (connection) connection->send_text(event.dump());
    }

    void disconnect() {
        std::lock_guard<std::mutex> guard(mutex);
        cancelled = true;
        connection = nullptr;
    }
};

void ClassroomSockets::registerRoutes(App& app) {
    auto& guard = app.get_middleware<LocalRequestGuard>();
    const auto accept = [&guard](const crow::request& request, void**) {
        return guard.allows(request);
    };
    const auto open = [this](Connection& connection) {
        auto state = std::make_shared<Session>();
        state->connection = &connection;
        std::lock_guard<std::mutex> lock(mutex_);
        if (!stopping_) sessions_[&connection] = std::move(state);
    };
    const auto closed = [this](Connection& connection, const std::string&, uint16_t) {
        close(connection);
    };
    const auto subscription = [this](Connection& connection, const std::string& message, bool binary) {
        if (!binary) subscribe(find(connection), message);
    };

    CROW_WEBSOCKET_ROUTE(app, "/ws/classroom").onaccept(accept).onopen(open).onclose(closed)
        .onmessage([this](Connection& connection, const std::string& message, bool binary) {
            if (!binary) ask(find(connection), message, true);
        });
    CROW_WEBSOCKET_ROUTE(app, "/ws/ask").onaccept(accept).onopen(open).onclose(closed)
        .onmessage([this](Connection& connection, const std::string& message, bool binary) {
            if (!binary) ask(find(connection), message, false);
        });
    // 新旧订阅共享事件，刷新与断线恢复不会重复请求模型。
    CROW_WEBSOCKET_ROUTE(app, "/ws/learn/next").onaccept(accept).onopen(open).onclose(closed).onmessage(subscription);
    CROW_WEBSOCKET_ROUTE(app, "/ws/learning-agent").onaccept(accept).onopen(open).onclose(closed).onmessage(subscription);
}

ClassroomSockets::Handle ClassroomSockets::find(Connection& connection) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = sessions_.find(&connection);
    return it == sessions_.end() ? nullptr : it->second;
}

void ClassroomSockets::close(Connection& connection) {
    Handle state;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = sessions_.find(&connection);
        if (it == sessions_.end()) return;
        state = std::move(it->second);
        sessions_.erase(it);
    }
    state->disconnect();
}

void ClassroomSockets::launch(const Handle& state, std::function<void()> work) {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ || state->cancelled) return;
        workers_.remove_if([](auto& worker) {
            return worker.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        });
        workers_.push_back(std::async(std::launch::async, std::move(work)));
    } catch (const std::system_error&) {
        state->busy = false;
        state->send({{"type", "error"}, {"message", "任务暂时无法启动，请稍后重试。"}});
    }
}

void ClassroomSockets::stop() {
    decltype(sessions_) sessions;
    decltype(workers_) workers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        sessions.swap(sessions_);
        workers.swap(workers_);
    }
    // 先断开所有发送目标，再在锁外等待。等待中的任务每次唤醒都会检查取消标记。
    for (auto& entry : sessions) entry.second->disconnect();
    for (auto& worker : workers) worker.wait();
}

void ClassroomSockets::ask(const Handle& state, const std::string& message, bool classroom) {
    if (!state) return;
    const auto body = nlohmann::json::parse(message, nullptr, false);
    if (!body.is_object() || (body.contains("type") && !body.at("type").is_string())) { state->send({{"type", "error"}, {"message", "消息格式无效"}}); return; }
    if (body.value("type", "") == "stop") {
        // 停止生成后仍发送终态，让客户端解除等待；只有断开连接才终止投递。
        std::string taskId;
        {
            std::lock_guard<std::mutex> guard(state->mutex);
            if (!state->busy) return;
            state->stopRequested = true;
            taskId = state->taskId;
        }
        if (!taskId.empty()) try { gangyi::Database db; db.open(databasePath_);
            gangyi::agentControl(db, application::localAgentAccess(db), {{"command", "cancel"}, {"taskId", taskId}});
        } catch (...) { /* 已完成或失效任务仍保留已有结果。 */ }
        return;
    }
    if (body.value("type", "") != "ask") return;
    {
        std::lock_guard<std::mutex> guard(state->mutex);
        if (!state->connection || state->busy.exchange(true)) return;
        state->stopRequested = false;
    }
    launch(state, [state, body, classroom, databasePath = databasePath_] {
        nlohmann::json terminal;
        try {
            gangyi::Database db; db.open(databasePath); const auto access = application::localAgentAccess(db);
            nlohmann::json event;
            if (classroom && body.contains("kind")) event = gangyi::agentLegacyEvent(db, access, body);
            else {
                static std::atomic_uint64_t sequence{0};
                event = {{"type", "chat"}, {"courseId", body.value("courseId", "")}, {"text", body.at("question")},
                    {"requestId", body.value("requestId", "chat-" + application::nowIso8601() + "-" + std::to_string(++sequence))},
                    {"conversationId", body.value("conversationId", "general")}};
                if (body.contains("lessonId")) event["lessonId"] = body.at("lessonId");
                if (body.contains("material")) event["material"] = body.at("material");
                if (body.contains("examQuestion")) event["examQuestion"] = body.at("examQuestion");
                if (body.contains("selection")) event["selection"] = body.at("selection");
            }
            const auto created = gangyi::agentSubmit(db, access, event); const auto taskId = created.at("id").get<std::string>();
            { std::lock_guard<std::mutex> guard(state->mutex); state->taskId = taskId; }
            if (state->stopRequested) gangyi::agentControl(db, access, {{"command", "cancel"}, {"taskId", taskId}});
            int sequence = 0;
            while (!state->cancelled) {
                const auto task = application::localAgentView(db, taskId, sequence);
                for (const auto& item : task.at("events")) if (item.value("seq", 0) > sequence) {
                    sequence = item.at("seq");
                    if (item.value("type", "") == "delta" && item.value("field", "") == "message")
                        { auto value = item; value["taskId"] = taskId; state->send(value); }
                    else if (item.value("type", "") == "stream_status")
                        { auto value = item; value["taskId"] = taskId; state->send(value); }
                }
                const auto status = task.value("status", "");
                if (status != "pending" && status != "running") {
                    const bool valid = status == "ready" || status == "waiting_student";
                    terminal = {{"type", valid || status == "cancelled" ? "done" : "error"}, {"cancelled", status == "cancelled"},
                        {"message", task.value("error", task.value("message", "本次任务已停止，已有记录保留。"))},
                        {"model", task.value("model", "")}, {"taskId", taskId}, {"version", task.value("version", 0)}, {"taskStatus", status}};
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        } catch (const std::exception& error) { terminal = {{"type", "error"}, {"message", error.what()}}; }
        {
            // 先释放上一问，再提交终态。收到终态的客户端可以立即提交追问。
            std::lock_guard<std::mutex> guard(state->mutex);
            state->taskId.clear();
            state->busy = false;
            if (state->connection && !terminal.is_null()) state->connection->send_text(terminal.dump());
        }
    });
}

void ClassroomSockets::subscribe(const Handle& state, const std::string& message) {
    if (!state || state->busy.exchange(true)) return;
    const auto body = nlohmann::json::parse(message, nullptr, false);
    if (!body.is_object() || (!body.value("taskId", nlohmann::json()).is_string() && !body.value("id", nlohmann::json()).is_string()) ||
        !body.value("afterSeq", nlohmann::json(0)).is_number_integer()) {
        state->send({{"type", "failed"}, {"message", "任务标识无效。"}}); state->busy = false; return;
    }
    launch(state, [state, body, databasePath = databasePath_] {
        try {
            gangyi::Database db; db.open(databasePath); int sequence = body.value("afterSeq", 0);
            const auto taskId = body.value("taskId", body.value("id", ""));
            std::string previousState;
            while (!state->cancelled) {
                const auto updateRevision = gangyi::agentUpdateRevision();
                const auto task = application::localAgentView(db, taskId, sequence);
                for (const auto& event : task.value("events", nlohmann::json::array())) if (event.value("seq", 0) > sequence) {
                    auto value = event; value["taskId"] = task.at("id");
                    if (value.value("type", "") == "ready" && task.contains("lesson")) value["href"] = task.at("lesson").at("href");
                    state->send(value); sequence = event.at("seq");
                }
                const auto snapshot = task.dump();
                if (snapshot != previousState) {
                    state->send({{"type", "state"}, {"task", task}});
                    previousState = snapshot;
                }
                const auto status = task.value("status", "");
                if (status != "pending" && status != "running") break;
                // 任务提交后立即唤醒，不再固定等满轮询间隔；超时保留异常路径和退出检查。
                gangyi::agentWaitForUpdate(updateRevision, 100);
            }
        } catch (const std::exception& error) { state->send({{"type", "failed"}, {"message", error.what()}}); }
        state->busy = false;
    });
}

}  // namespace gangyi::http
