include(FetchContent)

set(bundledCrowDir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Crow-1.3.0")
set(bundledJsonDir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/json-3.11.3")
# 在执行任何依赖的 CMakeLists 或补丁前，核对预置的 Windows 缓存。
if(WIN32)
    include(cmake/VerifyWindowsDependencyCache.cmake)
    set(bundledAsioDir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/asio-asio-1-28-2")
    set(SQLITE_AMALG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite/sqlite-amalgamation-3530400")
    set(CURL_MINGW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/curl/curl-8.22.0_1-win64-mingw")
    if(EXISTS "${bundledCrowDir}" OR IS_SYMLINK "${bundledCrowDir}")
        gangyi_verify_dependency_cache("${bundledCrowDir}"
            4dd6fe5c0d8ff499a96852f50fafca5621236907226f9787a060ba3fca3e9f4d ALLOW_CROW_PATCHES)
    endif()
    if(EXISTS "${bundledJsonDir}" OR IS_SYMLINK "${bundledJsonDir}")
        gangyi_verify_dependency_cache("${bundledJsonDir}"
            9e8fb5fe0fc3e7054de57a5aac5b451d7f51f6091828b8ddc9b1116ced66e5ca)
    endif()
    if(EXISTS "${bundledAsioDir}" OR IS_SYMLINK "${bundledAsioDir}")
        gangyi_verify_dependency_cache("${bundledAsioDir}"
            022c20bf082522381f774268d7719be1bef884c37ab962d00bafa9bc1b33fb11)
    endif()
    if(EXISTS "${SQLITE_AMALG_DIR}" OR IS_SYMLINK "${SQLITE_AMALG_DIR}")
        gangyi_verify_dependency_cache("${SQLITE_AMALG_DIR}"
            b75b857f6ee196fb97ad998a89e905e135f37aeccd7db5645f3d88eece3bd124)
    endif()
    if(EXISTS "${CURL_MINGW_DIR}" OR IS_SYMLINK "${CURL_MINGW_DIR}")
        gangyi_verify_dependency_cache("${CURL_MINGW_DIR}"
            d8be997b49672a0ab0c7de9d26d41ef079078fae9283b9798f1ced6e13b2603f)
    endif()
endif()

# 优先使用本地依赖；缺失时由 FetchContent 拉取。
if(EXISTS "${bundledCrowDir}")
    set(FETCHCONTENT_SOURCE_DIR_CROW "${bundledCrowDir}")
endif()
if(EXISTS "${bundledJsonDir}")
    set(FETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON "${bundledJsonDir}")
endif()
# Windows 使用固定版本的 Asio，Crow 使用正式版本修复连接释放问题。
if(WIN32)
    set(ASIO_INCLUDE_DIR "${bundledAsioDir}/asio/include")
    if(EXISTS "${ASIO_INCLUDE_DIR}/asio.hpp")
        set(FETCHCONTENT_SOURCE_DIR_ASIO "${bundledAsioDir}")
        set(ASIO_FOUND TRUE CACHE INTERNAL "")
    endif()
endif()

FetchContent_Declare(
    Crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG 537b44d3d3faa88095885c876aad2059d3315e93
    GIT_SHALLOW FALSE
)

# 核对 nlohmann/json 3.11.3 固定提交的源码归档，下载时校验完整摘要。
cmake_policy(PUSH)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(
    nlohmann_json
    URL https://codeload.github.com/nlohmann/json/zip/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03
    URL_HASH SHA256=42013e884a8a38d2a974619844a294de614dab4bc14e0ad23711ef4dacbb24c1
)
cmake_policy(POP)

set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CROW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(Crow nlohmann_json)
include(cmake/PatchCrowWebsocketRegistry.cmake)
# 延迟响应会清空持有连接的完成回调；发送期间必须另持有连接，避免提前析构。
set(crowHttpHeader "${crow_SOURCE_DIR}/include/crow/http_connection.h")
file(READ "${crowHttpHeader}" crowHttpSource)
if(NOT crowHttpSource MATCHES "response_lifetime = this->shared_from_this")
    string(REPLACE "void complete_request()\n        {"
        "void complete_request()\n        {\n            const auto response_lifetime = this->shared_from_this();"
        crowHttpPatched "${crowHttpSource}")
    if(crowHttpPatched STREQUAL crowHttpSource)
        message(FATAL_ERROR "无法保护 Crow 延迟响应的连接生命周期")
    endif()
    file(WRITE "${crowHttpHeader}" "${crowHttpPatched}")
endif()
# 完成回调会清空响应自身保存的回调；局部副本必须覆盖 end() 后续的成员写入。
set(crowResponseHeader "${crow_SOURCE_DIR}/include/crow/http_response.h")
file(READ "${crowResponseHeader}" crowResponseSource)
if(NOT crowResponseSource MATCHES "const auto completion_handler = complete_request_handler_")
    string(REPLACE "                if (complete_request_handler_)\n                {\n                    complete_request_handler_();"
        "                const auto completion_handler = complete_request_handler_;\n                if (completion_handler)\n                {\n                    completion_handler();"
        crowResponsePatched "${crowResponseSource}")
    if(crowResponsePatched STREQUAL crowResponseSource)
        message(FATAL_ERROR "无法保护 Crow 响应结束时的完成回调")
    endif()
    file(WRITE "${crowResponseHeader}" "${crowResponsePatched}")
endif()
# 流式备课重放会连续发送多帧；上一轮写入完成前不能交换仍被异步使用的缓冲区。
set(crowWebsocketHeader "${crow_SOURCE_DIR}/include/crow/websocket.h")
file(READ "${crowWebsocketHeader}" crowWebsocketSource)
if(NOT crowWebsocketSource MATCHES "write_buffers_\\.empty\\(\\) \\|\\| !sending_buffers_\\.empty\\(\\)")
    string(REPLACE "if (write_buffers_.empty()) return;"
        "if (write_buffers_.empty() || !sending_buffers_.empty()) return;"
        crowWebsocketPatched "${crowWebsocketSource}")
    if(crowWebsocketPatched STREQUAL crowWebsocketSource)
        message(FATAL_ERROR "无法保护 WebSocket 在途写入缓冲区")
    endif()
    file(WRITE "${crowWebsocketHeader}" "${crowWebsocketPatched}")
endif()
# Crow 1.2.0 的空请求构造函数未初始化协议标志，复用连接时会触发未定义行为。
set(crowRequestHeader "${crow_SOURCE_DIR}/include/crow/http_request.h")
file(READ "${crowRequestHeader}" crowRequestSource)
set(crowOriginalConstructor "method(HTTPMethod::Get)")
set(crowFixedConstructor "method(HTTPMethod::Get), http_ver_major(0), http_ver_minor(0), keep_alive(false), close_connection(false), upgrade(false)")
if(NOT crowRequestSource MATCHES "keep_alive\\(false\\), close_connection\\(false\\), upgrade\\(false\\)")
    string(REPLACE "${crowOriginalConstructor}" "${crowFixedConstructor}" crowPatchedSource "${crowRequestSource}")
    if(crowPatchedSource STREQUAL crowRequestSource)
        message(FATAL_ERROR "无法修复 Crow 1.2.0 的请求初始化")
    endif()
    file(WRITE "${crowRequestHeader}" "${crowPatchedSource}")
endif()
# Crow 1.2.0 在客户端提前断开后仍会读取对端地址，remote_endpoint() 抛异常会让工作线程直接退出。
set(crowSocketHeader "${crow_SOURCE_DIR}/include/crow/socket_adaptors.h")
file(READ "${crowSocketHeader}" crowSocketSource)
set(crowSocketPatched "${crowSocketSource}")
if(NOT crowSocketSource MATCHES "remote_endpoint\\(ec\\)")
    string(REPLACE
        "            return socket_.remote_endpoint();"
        "            error_code ec;\n            const auto endpoint = socket_.remote_endpoint(ec);\n            return ec ? tcp::endpoint() : endpoint;"
        crowSocketPatched "${crowSocketPatched}")
    string(REPLACE
        "            return raw_socket().remote_endpoint();"
        "            error_code ec;\n            const auto endpoint = raw_socket().remote_endpoint(ec);\n            return ec ? tcp::endpoint() : endpoint;"
        crowSocketPatched "${crowSocketPatched}")
    if(crowSocketPatched STREQUAL crowSocketSource)
        message(FATAL_ERROR "无法修复 Crow 1.2.0 的对端地址读取")
    endif()
endif()
# 请求处理还会调用 address()，两个补丁合并后再写入同一个头文件。
set(crowAddressPatched "${crowSocketPatched}")
string(REPLACE
    "            return socket_.remote_endpoint().address().to_string();"
    "            error_code ec;\n            const auto endpoint = socket_.remote_endpoint(ec);\n            return ec ? std::string() : endpoint.address().to_string();"
    crowAddressPatched "${crowAddressPatched}")
string(REPLACE
    "            return ssl_socket_->lowest_layer().remote_endpoint().address().to_string();"
    "            error_code ec;\n            const auto endpoint = ssl_socket_->lowest_layer().remote_endpoint(ec);\n            return ec ? std::string() : endpoint.address().to_string();"
    crowAddressPatched "${crowAddressPatched}")
if(crowAddressPatched MATCHES "remote_endpoint\\(\\)\\.address\\(\\)")
    message(FATAL_ERROR "Crow 仍存在提前断开时会抛异常的地址读取")
endif()
if(NOT crowAddressPatched STREQUAL crowSocketSource)
    file(WRITE "${crowSocketHeader}" "${crowAddressPatched}")
endif()
if(WIN32 AND "${crow_SOURCE_DIR}" STREQUAL "${bundledCrowDir}")
    gangyi_verify_dependency_cache("${bundledCrowDir}"
        7726a1cdd3eb26465bf0fd96b9583eebb9c64240ade5669cddbd7c4643caed15)
endif()
if(WIN32)
    # 先声明默认 SDK 的完整校验值，保留调用方指定其他 SDK 版本的方式。
    if(NOT DEFINED WEBVIEW_MSWEBVIEW2_VERSION OR WEBVIEW_MSWEBVIEW2_VERSION STREQUAL "1.0.1150.38")
        cmake_policy(PUSH)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        FetchContent_Declare(microsoft_web_webview2
            URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.1150.38/microsoft.web.webview2.1.0.1150.38.nupkg
            URL_HASH SHA256=921c004bd1764b585496b2eb3eec0a59a9a98e698246f1d9a3f1c08d1d84ebd5
        )
        cmake_policy(POP)
    endif()

    # webview 0.12.0 对应的固定提交。
    FetchContent_Declare(
        webview
        GIT_REPOSITORY https://github.com/webview/webview.git
        GIT_TAG 3ab4b5d722438fc8a13e6ca830c5e2372d19a01d
    )
    FetchContent_MakeAvailable(webview)
endif()

# SQLite：Windows 使用本地 amalgamation，Linux 使用系统库。
if(WIN32 AND EXISTS "${SQLITE_AMALG_DIR}/sqlite3.c")
    add_library(sqlite3_amalgamation STATIC ${SQLITE_AMALG_DIR}/sqlite3.c)
    target_include_directories(sqlite3_amalgamation PUBLIC ${SQLITE_AMALG_DIR})
    set(GANGYI_SQLITE_LIB sqlite3_amalgamation)
else()
    find_package(SQLite3 REQUIRED)
    set(GANGYI_SQLITE_LIB SQLite::SQLite3)
endif()
# CURL：Windows 使用本地 MinGW 开发包，Linux 使用系统库。
if(WIN32 AND EXISTS "${CURL_MINGW_DIR}/include/curl/curl.h")
    set(GANGYI_CURL_INCLUDE ${CURL_MINGW_DIR}/include)
    # 官方 Windows 包的 libcurl DLL 已静态包含传输层依赖，这里只链接导入库。
    set(GANGYI_CURL_LINK ${CURL_MINGW_DIR}/lib/libcurl.dll.a)
else()
    find_package(CURL REQUIRED)
    find_package(OpenSSL REQUIRED)
    set(GANGYI_CURL_INCLUDE "")
    set(GANGYI_CURL_LINK CURL::libcurl OpenSSL::Crypto)
endif()
