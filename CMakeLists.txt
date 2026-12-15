cmake_minimum_required(VERSION 3.20)

project(gangyiAI VERSION 5.7.10 LANGUAGES C CXX)

# 提示词编译进程序，并以源码摘要追踪每次请求实际使用的模块。
include(cmake/TeachingPrompts.cmake)
include(cmake/PeriodicElements.cmake)
include(cmake/LewisMolecules.cmake)
include(cmake/CirculationData.cmake)
include(cmake/ClozeExample.cmake)
include(cmake/GeographyAssets.cmake)

if(WIN32)
    enable_language(RC)
    set(GANGYI_FILE_DESCRIPTION "钢一定制AI 服务")
    set(GANGYI_ORIGINAL_FILENAME "gangyiAI.exe")
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/gangyiAI.rc.in
        ${CMAKE_CURRENT_BINARY_DIR}/gangyiAI-service.rc
        @ONLY
    )
    set(GANGYI_SERVICE_RESOURCE ${CMAKE_CURRENT_BINARY_DIR}/gangyiAI-service.rc)
    set(GANGYI_FILE_DESCRIPTION "钢一定制AI 启动器")
    set(GANGYI_ORIGINAL_FILENAME "gangyiAI-launcher.exe")
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/resources/windows/gangyiAI.rc.in
        ${CMAKE_CURRENT_BINARY_DIR}/gangyiAI-launcher.rc
        @ONLY
    )
    set(GANGYI_LAUNCHER_RESOURCE ${CMAKE_CURRENT_BINARY_DIR}/gangyiAI-launcher.rc)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()
# 部分 MinGW GCC 16.1 包遗漏原子计数配置，混用互斥锁与原子操作会损坏共享指针。
# 对应上游修复：https://github.com/msys2/MINGW-packages/pull/29502
if(MINGW AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16.1
    AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16.2 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("#include <bits/c++config.h>\n#ifndef _GLIBCXX_ATOMIC_WORD_BUILTINS\n#error missing_atomic_refcount_configuration\n#endif\nint main() { return 0; }"
        GANGYI_TOOLCHAIN_ATOMIC_REFCOUNT)
    if(NOT GANGYI_TOOLCHAIN_ATOMIC_REFCOUNT)
        add_compile_definitions(_GLIBCXX_ATOMIC_WORD_BUILTINS=1)
        message(STATUS "已补齐 MinGW GCC 16.1 的共享指针原子计数配置")
    endif()
endif()

include(cmake/Dependencies.cmake)
option(GANGYI_PREVIEW_BUILD "使用独立的我的AI试用档案" OFF)
option(GANGYI_OFFLINE_CANDIDATE "显示离线候选版本说明" OFF)
option(GANGYI_TEACHING_PREVIEW "使用独立的教学优化试用档案" OFF)

include(cmake/Core.cmake)

# 应用层只依赖业务服务，可以在不启动 HTTP 服务的情况下测试。
add_library(gangyi-application STATIC src/application/learning_actions.cpp)
target_include_directories(gangyi-application PUBLIC src)
target_link_libraries(gangyi-application PUBLIC gangyi-agent)

add_library(gangyi-http STATIC
    src/http/request.cpp src/http/sockets.cpp src/image_goal_analyzer.cpp
    src/http/pages_routes.cpp src/http/personal_routes.cpp
    src/http/learning_routes.cpp src/http/planning_routes.cpp
    src/http/agent_routes.cpp src/http/exam_routes.cpp
    src/http/deep_course_routes.cpp src/http/courses_routes.cpp src/http/system_routes.cpp)
target_include_directories(gangyi-http PUBLIC ${ASIO_INCLUDE_DIR})
target_link_libraries(gangyi-http PUBLIC Crow::Crow gangyi-application PRIVATE gangyi-pages)
# 路由分别增量编译，只在 HTTP 层预编译体积较大的框架头文件。
target_precompile_headers(gangyi-http PRIVATE <crow.h> <nlohmann/json.hpp>)

add_executable(gangyiAI src/main.cpp ${GANGYI_SERVICE_RESOURCE})
target_link_libraries(gangyiAI PRIVATE gangyi-http)
if(WIN32)
    target_link_libraries(gangyiAI PRIVATE mswsock bcrypt crypt32 user32)
endif()

if(WIN32)
    add_library(gangyi-launcher-support STATIC src/launcher_support.cpp)
    target_include_directories(gangyi-launcher-support PUBLIC include)
    target_link_libraries(gangyi-launcher-support PUBLIC ${GANGYI_SQLITE_LIB})
    target_compile_definitions(gangyi-launcher-support PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_executable(gangyiAI-launcher WIN32 src/windows_launcher.cpp ${GANGYI_LAUNCHER_RESOURCE})
    target_link_libraries(gangyiAI-launcher PRIVATE webview::core gangyi-launcher-support gangyi-ai
        advapi32 bcrypt comdlg32 gdi32 shell32 ole32)
    if(GANGYI_OFFLINE_CANDIDATE)
        target_compile_definitions(gangyiAI-launcher PRIVATE GANGYI_OFFLINE_CANDIDATE=1)
    endif()
    if(GANGYI_TEACHING_PREVIEW)
        target_compile_definitions(gangyiAI-launcher PRIVATE GANGYI_TEACHING_PREVIEW=1)
    endif()
    if(GANGYI_PREVIEW_BUILD)
        target_compile_definitions(gangyiAI-launcher PRIVATE GANGYI_MY_AI_PREVIEW=1)
    endif()

    add_executable(gangyiAI-source-reader src/source_reader.cpp)
    target_link_libraries(gangyiAI-source-reader PRIVATE webview::core nlohmann_json::nlohmann_json ole32 user32)
    target_compile_definitions(gangyiAI-source-reader PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    add_custom_command(TARGET gangyiAI-source-reader POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pdfium-8100/bin/pdfium.dll $<TARGET_FILE_DIR:gangyiAI-source-reader>)
    if(MINGW)
        target_link_options(gangyiAI-source-reader PRIVATE -municode -static-libgcc -static-libstdc++)
    endif()
endif()
if(MINGW)
    target_link_options(gangyiAI PRIVATE -static-libgcc -static-libstdc++)
    target_link_options(gangyiAI-launcher PRIVATE -municode -static-libgcc -static-libstdc++)
endif()

# 只修改前端时服务不会重新链接。两个程序共用同一份公开资源，避免并行写入同一目录。
set(publicCopyCommand copy_directory)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(publicCopyCommand copy_directory_if_different)
endif()
add_custom_target(gangyi-public-assets
    COMMAND "${CMAKE_COMMAND}" -E ${publicCopyCommand}
        "${CMAKE_CURRENT_SOURCE_DIR}/public" "$<TARGET_FILE_DIR:gangyiAI>/public"
    VERBATIM)
add_dependencies(gangyiAI gangyi-public-assets)
if(TARGET gangyiAI-source-reader)
    add_dependencies(gangyiAI-source-reader gangyi-public-assets)
endif()

# Windows：复制 curl 运行时 DLL。
if(GANGYI_CURL_INCLUDE AND EXISTS ${CURL_MINGW_DIR}/bin/libcurl-x64.dll)
    add_custom_command(TARGET gangyiAI POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CURL_MINGW_DIR}/bin/libcurl-x64.dll
            $<TARGET_FILE_DIR:gangyiAI>/libcurl-x64.dll
    )
    if(EXISTS ${CURL_MINGW_DIR}/bin/curl-ca-bundle.crt)
        add_custom_command(TARGET gangyiAI POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CURL_MINGW_DIR}/bin/curl-ca-bundle.crt
                $<TARGET_FILE_DIR:gangyiAI>/curl-ca-bundle.crt
        )
    endif()
endif()

# 产品源码快照不携带开发测试。
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/Tests.cmake")
    include(CTest)
    if(BUILD_TESTING)
        include(tests/Tests.cmake)
    endif()
endif()
