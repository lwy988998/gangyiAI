# 同一配置只编译一次业务实现，服务、启动器和测试使用同一批库。
find_package(Threads REQUIRED)
add_library(gangyi-headers INTERFACE)
target_include_directories(gangyi-headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(gangyi-headers INTERFACE nlohmann_json::nlohmann_json)

add_library(gangyi-storage STATIC src/db.cpp src/course_service.cpp src/progress_service.cpp)
target_link_libraries(gangyi-storage PUBLIC gangyi-headers ${GANGYI_SQLITE_LIB})

# AI 调用统计直接使用 SQLite，不要求网络客户端依赖课程服务。
add_library(gangyi-ai STATIC
    src/ai_client.cpp src/ai_activity.cpp src/search_client.cpp src/structured_reply.cpp)
target_include_directories(gangyi-ai PUBLIC ${GANGYI_CURL_INCLUDE})
target_link_libraries(gangyi-ai PUBLIC gangyi-headers ${GANGYI_CURL_LINK} Threads::Threads
    PRIVATE ${GANGYI_SQLITE_LIB})
if(WIN32)
    target_link_libraries(gangyi-ai PUBLIC ws2_32)
endif()

add_library(gangyi-learning STATIC
    src/classroom_service.cpp src/learning_flow.cpp src/next_lesson.cpp
    src/learning_generator.cpp src/profile_service.cpp src/my_ai.cpp)
target_link_libraries(gangyi-learning PUBLIC gangyi-storage gangyi-ai)

add_library(gangyi-exam STATIC src/exam_explanation.cpp src/exam_sources.cpp src/library_io.cpp)
target_link_libraries(gangyi-exam PUBLIC gangyi-storage gangyi-ai)

add_library(gangyi-agent STATIC
    src/agent_stream.cpp src/agent_preferences.cpp src/agent_profiles.cpp
    src/independent_chat.cpp src/my_ai_tools.cpp src/learning_library.cpp
    src/agent_curriculum.cpp src/agent_lessons.cpp src/deep_course.cpp src/learning_agent.cpp)
target_link_libraries(gangyi-agent PUBLIC gangyi-learning gangyi-exam gangyi-teaching-prompts)
if(GANGYI_OFFLINE_CANDIDATE)
    target_compile_definitions(gangyi-agent PUBLIC GANGYI_OFFLINE_CANDIDATE=1)
elseif(GANGYI_TEACHING_PREVIEW AND WIN32)
    target_compile_definitions(gangyi-agent PUBLIC GANGYI_TEACHING_PREVIEW=1)
endif()

# 旧版独立规划与生成器仍可单独构建，统一主控的运行目标不需要这些实现。
add_library(gangyi-legacy-planning STATIC EXCLUDE_FROM_ALL
    src/plan_cache.cpp src/plan_adapter.cpp src/quality_gate.cpp src/home_recommendations.cpp)
target_link_libraries(gangyi-legacy-planning PUBLIC gangyi-learning)

add_library(gangyi-generators STATIC EXCLUDE_FROM_ALL src/ask_generator.cpp src/plan_generator.cpp src/phase_generator.cpp)
target_link_libraries(gangyi-generators PUBLIC gangyi-ai)

add_library(gangyi-pages STATIC src/page_renderer.cpp src/my_ai_pages.cpp src/exam_page.cpp)
target_link_libraries(gangyi-pages PUBLIC gangyi-headers)
