#pragma once

#include "http/routes.hpp"
#include "ai_activity.hpp"

#include <chrono>
#include <mutex>
#include <thread>

namespace gangyi::http {

// 路由先返回确认，再停止监听。并发退出请求只启动一次，且线程在应用析构前回收。
class Shutdown {
public:
    void request(App& app) {
        std::call_once(started_, [&] {
            worker_ = std::thread([&app] {
                AIActivity::shutdown();
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                app.stop();
            });
        });
    }

    ~Shutdown() {
        if (worker_.joinable()) worker_.join();
    }

private:
    std::once_flag started_;
    std::thread worker_;
};

}  // namespace gangyi::http
