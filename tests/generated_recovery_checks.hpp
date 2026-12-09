#pragma once
#include "deep_course.hpp"
#include "my_ai.hpp"

static Json generatedRecoveryProgram(int attempt) {
    return {{"id", "attempt-" + std::to_string(attempt)}, {"type", "generated_lab"},
    {"title", "自编程序"}, {"schemaVersion", 1}, {"objective", "测试动态规则"}, {"assumptions", "工程夹具，不是学科证据"},
    {"variables", Json::array({{{"id", "x"}, {"label", "自变量"}, {"min", 0}, {"max", 10}, {"step", 1}, {"initial", 2}, {"control", "number"}}})},
    {"derived", Json::array()}, {"scene", Json::array({{{"kind", "circle"}, {"x", "x"}, {"y", 40}, {"r", 5}}})},
    {"readouts", Json::array()}, {"actions", Json::array()}};
}

// 使用真实生成工具与数据库；模拟模型只决定动作，不伪造工具校验回执。
void runGeneratedRecoveryChecks(const std::filesystem::path& root) {
    for (int scenario : {0, 1, 2}) {
        const auto path = root / ("generated-recovery-" + std::to_string(scenario) + ".db");
        gangyi::Database db; db.open(path.string()); db.migrate();
        const gangyi::AgentAccess access{"generated-recovery", {"recovery-course"}};
        assert(db.insert(gangyi::Course{"recovery-course", {}, {}, "自主生成恢复", "deep", "自主生成恢复",
            {}, "ai", "active", "2026-12-07", "2026-12-07"}));
        const Json outline = {{"pedagogy", "deep-v1"}};
        assert(db.insert(gangyi::CourseSnapshot{"recovery-outline", "recovery-course", 1, outline.dump(), "2026-12-07"}));
        Json original = gangyi::normalizeDeepContent({
            {"lecture", Json::array({{{"id", "page"}, {"title", "保留原讲义"}, {"body", "继续文字教学"}, {"mediaIds", Json::array()}}})},
            {"slides", Json::array()}, {"media", Json::array()}});
        original["version"] = 7;
        const Json lesson = {{"id", "recovery-lesson"}, {"scopeId", access.scopeId}, {"courseId", "recovery-course"},
            {"title", "恢复课时"}, {"status", "ready"}, {"version", 1}, {"sections", Json::array()},
            {"timeline", Json::array()}, {"dialog", Json::array()}, {"deepContent", original}};
        assert(db.upsert(gangyi::ClassroomActivity{"recovery-lesson", "recovery-course", "agent-lesson",
            lesson.dump(), "2026-12-07", 0, 0}));
        if (scenario != 0) {
            gangyi::myAIWrite(db, "preferences", {{"version", 0},
                {"interactionFrequency", scenario == 1 ? "normal" : "low"}});
        }
        const auto task = gangyi::agentSubmit(db, access, {{"type", "inspect"}, {"lessonId", "recovery-lesson"},
            {"courseId", "recovery-course"}, {"requestId", "generated-recovery"}});
        // 提交任务时会先绑定课时，记录绑定后的课程以检查恢复过程有没有改写它。
        const auto originalRow = db.getClassroomActivity("recovery-lesson")->payload;
        int calls = 0, failuresSeen = 0, progressWrites = 0;
        bool successSeen = false, creationBlocked = false, rewriteBlocked = false;
        auto model = [&](const gangyi::ChatOptions& options, const auto& sink) {
            ++calls;
            if (calls == 1) {
                const std::string frequency = scenario == 0 ? "较多" : scenario == 1 ? "适中" : "较少";
                assert(std::any_of(options.messages.begin(), options.messages.end(), [&](const auto& message) {
                    return message.role == "system" && message.content.find("当前频率为" + frequency) != std::string::npos;
                }));
            }
            // 每次恢复都必须向模型提供真实错误和原请求，而不是只发泛化的重试提示。
            for (const auto& message : options.messages) {
                if (message.role != "user") continue;
                const auto value = Json::parse(message.content, nullptr, false);
                if (!value.is_object()) continue;
                if (value.contains("rejectedAction")) {
                    const auto result = value.at("toolResults").at(0).at("result");
                    assert(result.at("evaluationStatus") == "error" && result.at("saved") == false);
                    assert(value.at("rejectedAction").at("args").contains("media"));
                    const int count = result.at("recovery").at("failures");
                    const auto error = result.at("error").get<std::string>();
                    if (count == 1) assert(error.find("变量不存在") != std::string::npos);
                    if (count == 2) assert(error.find("除零") != std::string::npos);
                    if (count == 3) assert(error.find("variables") != std::string::npos);
                    failuresSeen = std::max(failuresSeen, count);
                    assert(result.at("recovery").at("retryAllowed") == (count < 3));
                }
                if (value.contains("toolError") && value.at("toolError").get<std::string>().find("用完两次") != std::string::npos) {
                    creationBlocked = creationBlocked || calls == 8;
                    rewriteBlocked = rewriteBlocked || calls == 9;
                }
                for (const auto& receipt : value.value("toolResults", Json::array()))
                    successSeen = successSeen || receipt.at("result").value("evaluationStatus", "") == "ready";
            }
            Json actions = Json::array();
            const bool bad = calls <= (scenario == 0 ? 3 : 5) && calls % 2 == 1;
            const bool good = (scenario == 0 && calls == 5) || (scenario == 2 && calls == 7);
            if (bad || good) {
                auto media = generatedRecoveryProgram(calls);
                if (bad && calls == 1) media["scene"][0]["x"] = "undefined_variable";
                if (bad && calls == 3) media["derived"] = Json::array({{{"id", "bad"}, {"expr", Json::array({"/", 1, 0})}}});
                if (bad && calls == 5) media.erase("variables");
                actions.push_back({{"id", "create-" + std::to_string(calls)}, {"tool", "create_generated_interaction"},
                    {"args", {{"lessonId", "recovery-lesson"}, {"view", "lecture"}, {"contentId", "page"}, {"media", media}}}});
            } else if (scenario == 2 && calls == 8) {
                actions.push_back({{"id", "rewrite"}, {"tool", "set_deep_content"},
                    {"args", {{"lessonId", "recovery-lesson"}, {"content", original}}}});
            } else if (calls % 2 == 0 && calls <= (scenario == 0 ? 4 : 6)) {
                actions.push_back({{"id", "progress-" + std::to_string(calls)}, {"tool", "recovery_progress"}, {"args", Json::object()}});
            }
            const auto message = scenario == 0 ? "互动已保存，请操作数值控件。" : "互动暂时无法使用，继续文字讲解。";
            return output({{"message", actions.empty() ? message : ""},
                {"actions", actions}, {"state", actions.empty() ? "completed" : "continue"}}, sink);
        };
        // 每个量子重建主控实例，预算不能只存在某次调用的内存中。
        for (int step = 0; step < 12; ++step) {
            gangyi::LearningAgent agent(path.string(), model);
            gangyi::registerDeepCourseTools(agent);
            agent.registerTool("recovery_progress", {"记录其它成功操作", false,
                [&](auto&, const auto&, const auto&, const auto&) {
                    ++progressWrites;
                    return gangyi::PreparedAgentTool{{{"progress", true}}, {}};
                }});
            agent.processQuantum(db, task.at("id"));
            const auto status = gangyi::agentView(db, access, task.at("id")).at("status");
            if (status != "pending" && status != "running") break;
        }
        const auto final = gangyi::agentView(db, access, task.at("id"));
        if (final.at("status") != "ready") std::cerr << final.dump(2) << '\n';
        assert(final.at("status") == "ready");
        const auto rawTask = Json::parse(db.getClassroomActivity(task.at("id"))->payload);
        assert(rawTask.at("generatedInteractionRecovery").at("failures") == (scenario == 0 ? 2 : 3));
        assert(failuresSeen == (scenario == 0 ? 2 : 3));
        assert(progressWrites == (scenario == 0 ? 2 : 3));
        const auto saved = Json::parse(db.getClassroomActivity("recovery-lesson")->payload);
        if (scenario == 0) {
            assert(successSeen && saved.at("deepContent").at("media").size() == 1);
            assert(saved.at("deepContent").at("version") == 7 && calls == 6);
        } else {
            assert(!successSeen && db.getClassroomActivity("recovery-lesson")->payload == originalRow);
            assert(rawTask.at("message") == "互动暂时无法使用，继续文字讲解。");
            assert(calls == (scenario == 1 ? 7 : 9));
            if (scenario == 2) assert(creationBlocked && rewriteBlocked);
        }
    }
}

// 覆盖备课入口、成品讲义与真实 finish_lesson 保存门槛。
void runGeneratedPreparationRecoveryChecks(const std::filesystem::path& root) {
    for (const bool fallback : {false, true}) {
        const auto path = root / (fallback ? "preparation-fallback.db" : "preparation-repair.db");
        gangyi::Database db;
        db.open(path.string());
        db.migrate();
        const gangyi::AgentAccess access{"generated-preparation", {"preparation-course"}};
        assert(db.insert(gangyi::Course{"preparation-course", {}, {}, "准备互动讲义", "deep",
            "准备互动讲义", {}, "ai", "active", "2026-12-08", "2026-12-08"}));
        const Json outline = {{"pedagogy", "deep-v1"}, {"courseStructure", {
            {{"stage", "观察变化"}, {"topics", {
                {{"id", "compare"}, {"title", "比较先后"}, {"legacyPhaseIndex", 1}, {"legacyTopicIndex", 1}}}}}}}};
        assert(db.insert(gangyi::CourseSnapshot{"preparation-outline", "preparation-course", 1,
            outline.dump(), "2026-12-08"}));
        if (fallback)
            gangyi::myAIWrite(db, "preferences", {{"version", 0}, {"pace", "逐步引导"}, {"interactionFrequency", "low"}});
        const auto task = gangyi::deepCourseStart(db, access,
            {{"courseId", "preparation-course"}, {"topicId", "compare"}}).at("task");
        int calls = 0, seenFailures = 0;
        bool exhaustedRejected = false, receivedGeneratedCapabilities = false;
        std::string lessonId, sectionId, nextSectionId;
        auto model = [&](const gangyi::ChatOptions& options, const auto& sink) {
            ++calls;
            Json actions = Json::array();
            const int saveCall = fallback ? 7 : 5;
            if (calls == 1) {
                assert(std::any_of(options.messages.begin(), options.messages.end(), [&](const auto& message) {
                    if (message.role != "system" ||
                        message.content.find("read_interactive_capabilities(types:[generated_lab])") == std::string::npos)
                        return false;
                    const bool defaultInteraction =
                        message.content.find("每节备课默认安排两个不同的可操作互动") != std::string::npos &&
                        message.content.find("第一个放在讲义第一步") != std::string::npos;
                    if (!fallback) return defaultInteraction;
                    return !defaultInteraction && message.content.find("当前频率为较少") != std::string::npos &&
                        message.content.find("三到五个短步骤") != std::string::npos;
                }));
                assert(std::any_of(options.messages.begin(), options.messages.end(), [](const auto& message) {
                    return message.role == "system" && message.content.find("一轮只推进一个概念") != std::string::npos;
                }));
                actions.push_back({{"id", "create"}, {"tool", "create_lesson"}, {"args", {
                    {"courseId", "preparation-course"}, {"topicId", "compare"}, {"title", "比较先后"},
                    {"purpose", "观察和记录变化"}, {"intent", "advance"}}}});
                actions.push_back({{"id", "generated-capabilities"}, {"tool", "read_interactive_capabilities"},
                    {"args", {{"types", Json::array({"generated_lab"})}}}});
            } else if (calls == 2) {
                for (const auto& message : options.messages) {
                    if (message.role != "user") continue;
                    const auto value = Json::parse(message.content, nullptr, false);
                    if (!value.is_object()) continue;
                    for (const auto& receipt : value.value("toolResults", Json::array())) {
                        if (receipt.at("id") == "create") lessonId = receipt.at("result").at("lessonId");
                        if (receipt.at("id") == "generated-capabilities") {
                            const auto& components = receipt.at("result").at("components");
                            receivedGeneratedCapabilities = components.size() == 1 && components.at(0).at("type") == "generated_lab";
                        }
                    }
                }
                assert(!lessonId.empty() && receivedGeneratedCapabilities);
                actions.push_back({{"id", "explain"}, {"tool", "append_section"}, {"args", {{"lessonId", lessonId},
                    {"section", {{"kind", "explanation"}, {"title", "先预测再观察"},
                        {"body", "记录改变一个条件之前与之后的差别。"}, {"helpType", "explanation"}}}}}});
                actions.push_back({{"id", "apply"}, {"tool", "append_section"}, {"args", {{"lessonId", lessonId},
                    {"section", {{"kind", "explanation"}, {"title", "再比较结果"},
                        {"body", "对照预测和实际记录，找出相同与不同。"}, {"helpType", "explanation"}}}}}});
            } else {
                const auto row = Json::parse(db.getClassroomActivity(lessonId)->payload);
                sectionId = row.at("sections").at(0).at("id");
                nextSectionId = row.at("sections").at(1).at("id");
                for (const auto& message : options.messages) {
                    if (message.role != "user") continue;
                    const auto value = Json::parse(message.content, nullptr, false);
                    if (!value.is_object()) continue;
                    if (value.contains("rejectedAction")) {
                        const auto& rejected = value.at("rejectedAction");
                        const auto& receipt = value.at("toolResults").at(0).at("result");
                        const int count = receipt.at("recovery").at("failures");
                        const auto error = receipt.at("error").get<std::string>();
                        assert(rejected.at("tool") == "set_deep_content" && receipt.at("saved") == false);
                        assert(receipt.at("scoringEligible") == false && receipt.at("recovery").at("maxFailures") == 3);
                        assert(error.find(rejected.at("args").at("content").at("media").at(1).at("id").get<std::string>()) != std::string::npos);
                        if (count == 1) assert(error.find("变量不存在") != std::string::npos);
                        if (count == 2) assert(error.find("除零") != std::string::npos);
                        if (count == 3) assert(error.find("variables") != std::string::npos &&
                            value.at("instruction").get<std::string>().find("finish_lesson") != std::string::npos);
                        seenFailures = std::max(seenFailures, count);
                    }
                    exhaustedRejected = exhaustedRejected || (!value.contains("rejectedAction") &&
                        value.value("toolError", "").find("用完两次") != std::string::npos);
                }
                if (calls == saveCall + 1) {
                    assert(row.at("deepContent").at("lecture").size() == 2);
                    actions.push_back({{"id", "finish"}, {"tool", "finish_lesson"}, {"args", {{"lessonId", lessonId}}}});
                } else {
                    assert(calls <= saveCall && row.at("status") == "draft");
                    assert(row.value("deepContent", Json::object()).value("lecture", Json::array()).empty());
                    Json refs = {"context"};
                    Json media = {{{"id", "context"}, {"type", "timeline"}, {"title", "观察顺序"},
                        {"events", {{{"label", "第一步"}, {"text", "先写预测"}}}}}};
                    if (!fallback || calls < saveCall) {
                        auto generated = generatedRecoveryProgram(calls);
                        if (calls == 3) generated["scene"][0]["x"] = "undefined_variable";
                        if (calls == 4) generated["derived"] = Json::array({{{"id", "bad"}, {"expr", {"/", 1, 0}}}});
                        if (fallback && calls == 5) generated.erase("variables");
                        refs.push_back(generated.at("id"));
                        media.push_back(std::move(generated));
                    }
                    Json content = {{"lecture", {{{"sectionId", sectionId}, {"mediaIds", refs}}, {{"sectionId", nextSectionId}}}},
                        {"slides", {{{"id", "slide"}, {"title", "写下变化"}, {"sourceSectionIds", {sectionId}}, {"mediaIds", refs}}}},
                        {"media", media}};
                    actions.push_back({{"id", "content-" + std::to_string(calls)}, {"tool", "set_deep_content"},
                        {"args", {{"lessonId", lessonId}, {"content", std::move(content)}}}});
                }
            }
            return output({{"message", ""}, {"teaching", {{"helpType", "none"}}}, {"actions", actions},
                {"state", calls == saveCall + 1 ? "completed" : "continue"}}, sink);
        };
        for (int step = 0; step < 12; ++step) {
            gangyi::LearningAgent agent(path.string(), model);
            gangyi::registerAgentLessonTools(agent);
            agent.processQuantum(db, task.at("id"));
            const auto status = gangyi::agentView(db, access, task.at("id")).at("status");
            if (status != "running" && status != "pending") break;
        }
        const auto final = gangyi::agentView(db, access, task.at("id"));
        if (final.at("status") != "ready")
            std::cerr << "备课流程未完成，调用次数：" << calls << "，回执次数：" << seenFailures
                      << "，末次错误：" << final.value("error", "") << '\n';
        assert(final.at("status") == "ready");
        const auto saved = Json::parse(db.getClassroomActivity(lessonId)->payload);
        const auto& content = saved.at("deepContent");
        assert(saved.at("status") == "ready" && content.at("version") == 1);
        assert(content.at("guidedLecture") == true && content.at("preparedSectionIds") == Json::array({sectionId, nextSectionId}));
        assert(content.at("lecture").at(0).at("body") == "记录改变一个条件之前与之后的差别。");
        assert(content.at("lecture").at(1).at("id") == nextSectionId);
        const auto position = gangyi::deepCourseSaveReadingPosition(db, access,
            {{"lessonId", lessonId}, {"contentVersion", 1}, {"position", {{"lectureStep", nextSectionId}}}});
        assert(position.at("position").at("lectureStep") == nextSectionId);
        bool invalidStepRejected = false;
        try {
            gangyi::deepCourseSaveReadingPosition(db, access,
                {{"lessonId", lessonId}, {"contentVersion", 1}, {"position", {{"lectureStep", "other-lesson-section"}}}});
        } catch (const std::invalid_argument&) {
            invalidStepRejected = true;
        }
        assert(invalidStepRejected);
        assert(content.at("slides").at(0).at("mediaIds") == content.at("lecture").at(0).at("mediaIds"));
        assert(content.at("media").at(0).at("id") == "context");
        if (fallback) {
            assert(calls == 8 && seenFailures == 3 && exhaustedRejected);
            assert(content.at("media").size() == 1 && content.at("lecture").at(0).at("mediaIds") == Json::array({"context"}));
        } else {
            assert(calls == 6 && seenFailures == 2 && !exhaustedRejected);
            assert(content.at("media").at(1).at("id") == "attempt-5");
            assert(content.at("lecture").at(0).at("mediaIds") == Json::array({"context", "attempt-5"}));
        }
    }
}
