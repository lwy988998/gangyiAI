# 回移 Crow #1136 的连接列表同步；关闭回调在快照锁外执行，允许回调重入移除连接。
if(NOT DEFINED CROW_APP_HEADER)
    set(CROW_APP_HEADER "${crow_SOURCE_DIR}/include/crow/app.h")
endif()
file(READ "${CROW_APP_HEADER}" crowRegistrySource)

function(gangyi_replace_crow_registry oldSource newSource)
    string(FIND "${crowRegistrySource}" "${newSource}" patchedAt)
    if(NOT patchedAt EQUAL -1)
        return()
    endif()
    string(FIND "${crowRegistrySource}" "${oldSource}" originalAt)
    string(FIND "${crowRegistrySource}" "${oldSource}" originalLastAt REVERSE)
    if(originalAt EQUAL -1 OR NOT originalAt EQUAL originalLastAt)
        message(FATAL_ERROR "Crow连接注册表结构不符合固定版本，拒绝跳过并发保护")
    endif()
    string(REPLACE "${oldSource}" "${newSource}" patchedSource "${crowRegistrySource}")
    set(crowRegistrySource "${patchedSource}" PARENT_SCOPE)
endfunction()

gangyi_replace_crow_registry([=[        void close_websockets()
        {
            for (auto websocket : websockets_)
            {
                CROW_LOG_INFO << "Quitting Websocket: " << websocket;
                websocket->close("Websocket Closed");
            }
        }]=] [=[        void close_websockets()
        {
            std::vector<std::shared_ptr<websocket::connection>> closing_websockets;
            {
                std::lock_guard<std::mutex> lock(gangyi_websockets_mutex_);
                closing_websockets = websockets_;
            }
            for (auto websocket : closing_websockets)
            {
                CROW_LOG_INFO << "Quitting Websocket: " << websocket;
                websocket->close("Websocket Closed");
            }
        }]=])
gangyi_replace_crow_registry([=[        void add_websocket(std::shared_ptr<websocket::connection> conn)
        {
            websockets_.push_back(conn);
        }]=] [=[        void add_websocket(std::shared_ptr<websocket::connection> conn)
        {
            std::lock_guard<std::mutex> lock(gangyi_websockets_mutex_);
            websockets_.push_back(conn);
        }]=])
gangyi_replace_crow_registry([=[        void remove_websocket(std::shared_ptr<websocket::connection> conn)
        {
            websockets_.erase(std::remove(websockets_.begin(), websockets_.end(), conn), websockets_.end());
        }]=] [=[        void remove_websocket(std::shared_ptr<websocket::connection> conn)
        {
            std::lock_guard<std::mutex> lock(gangyi_websockets_mutex_);
            websockets_.erase(std::remove(websockets_.begin(), websockets_.end(), conn), websockets_.end());
        }]=])
gangyi_replace_crow_registry([=[        std::vector<std::shared_ptr<websocket::connection>> websockets_;]=]
    [=[        std::mutex gangyi_websockets_mutex_;
        std::vector<std::shared_ptr<websocket::connection>> websockets_;]=])

file(READ "${CROW_APP_HEADER}" crowRegistryOriginal)
if(NOT crowRegistryOriginal STREQUAL crowRegistrySource)
    file(WRITE "${CROW_APP_HEADER}" "${crowRegistrySource}")
endif()
