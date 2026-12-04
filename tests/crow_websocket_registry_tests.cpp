#ifdef NDEBUG
#undef NDEBUG
#endif
#include <crow.h>
#include <atomic>
#include <cassert>
#include <memory>
#include <thread>
#include <vector>

namespace {
// 使用真实Crow注册表；探针关闭时立即重入移除，检查同步和锁外回调。
struct Probe final : crow::websocket::connection, std::enable_shared_from_this<Probe> {
    crow::SimpleApp& app;
    std::atomic<int>& alive;
    std::atomic<int>& closed;
    std::atomic<bool> closing{false};
    Probe(crow::SimpleApp& owner, std::atomic<int>& live, std::atomic<int>& completed)
        : app(owner), alive(live), closed(completed) { ++alive; }
    ~Probe() override { --alive; }
    void send_binary(std::string) override {}
    void send_text(std::string) override {}
    void send_ping(std::string) override {}
    void send_pong(std::string) override {}
    std::string get_remote_ip() override { return "127.0.0.1"; }
    std::string get_subprotocol() const override { return {}; }
    void close(const std::string&, uint16_t) override {
        if (!closing.exchange(true)) {
            ++closed;
            app.remove_websocket(shared_from_this());
        }
    }
};
}

int main() {
    crow::logger::setLogLevel(crow::LogLevel::Error);
    crow::SimpleApp app;
    std::atomic<int> alive{0}, closed{0};
    // 若在持有注册表互斥锁时调用close，此处会死锁。
    app.add_websocket(std::make_shared<Probe>(app, alive, closed));
    app.close_websockets();
    assert(alive == 0 && closed == 1);

    std::vector<std::thread> workers;
    for (int worker = 0; worker < 8; ++worker) workers.emplace_back([&] {
        for (int turn = 0; turn < 500; ++turn) {
            auto probe = std::make_shared<Probe>(app, alive, closed);
            app.add_websocket(probe);
            if (turn % 7 == 0) app.close_websockets();
            app.remove_websocket(probe);
        }
    });
    for (auto& worker : workers) worker.join();
    app.close_websockets();
    assert(alive == 0);
}
