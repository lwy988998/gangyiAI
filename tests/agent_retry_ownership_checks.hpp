#pragma once

#include <future>
#include <sqlite3.h>
#include "independent_chat.hpp"
#include "exam_explanation.hpp"

// 固定旧请求晚于新一轮开始才返回，验证重试时的任务身份不会被旧执行轮次接管。
void runRetryOwnershipChecks(const std::filesystem::path& root) {
    for (const std::string flow : {"learning", "independent", "exam"}) {
        for (const int scenario : {0, 1, 2, 3, 4, 5}) {
            const bool clearOnly = scenario == 3 || scenario == 4;
            const bool clearAfterNewInput = scenario == 4;
            const bool clearRollback = scenario == 5;
            const bool cancelOnly = scenario >= 2;
            if (cancelOnly && flow != "independent") continue;
            const bool lateError = scenario != 1;
            const auto path = root / (flow + (clearRollback ? "-clear-rollback.db" : clearAfterNewInput ? "-clear-new-input.db" : clearOnly ? "-clear-only.db" : cancelOnly ? "-cancel-only.db" : lateError ? "-late-error.db" : "-late-response.db"));
            gangyi::Database control;
            control.open(path.string());
            control.migrate();
            const gangyi::AgentAccess access{"retry-ownership", flow == "independent" ?
                std::vector<std::string>{"retry-course"} : std::vector<std::string>{}};
            Json submitted;
            std::string examId;
            if (flow == "independent") {
                assert(control.insert(gangyi::Course{"retry-course", "fixture", {}, "隔离学习目标", "deep",
                    "隔离课程", {}, "ai", "active", "2026-11-28", "2026-11-28"}));
                const Json lesson = {{"id", "retry-lesson"}, {"scopeId", access.scopeId}, {"courseId", "retry-course"},
                    {"title", "隔离课时"}, {"purpose", "停止重试隔离检查"}, {"status", "ready"}, {"version", 1},
                    {"sections", Json::array()}, {"timeline", Json::array()}, {"dialog", Json::array()}};
                assert(control.upsert(gangyi::ClassroomActivity{"retry-lesson", "retry-course", "agent-lesson",
                    lesson.dump(), "2026-11-28", 0, 0}));
                submitted = gangyi::independentChatSend(control, access, {{"lessonId", "retry-lesson"},
                    {"text", "独立聊天的原问题"}, {"requestId", "same-task-retry"}, {"webEnabled", false}}).at("task");
            } else if (flow == "exam") {
                const auto created = gangyi::examExplanationCreate(control, {{"requestId", "seed-upload"},
                    {"title", "隔离试卷"}, {"pages", Json::array({{{"name", "原卷.png"}, {"mimeType", "image/png"},
                        {"dataUrl", "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+/8fkAAAAASUVORK5CYII="}}})}});
                examId = created.at("id").get<std::string>();
                gangyi::examExplanationReserveTask(control, examId, "seed-recognition", "recognizing", std::string{});
                gangyi::examExplanationSetTask(control, examId, "seed-task", "recognizing", "seed-recognition");
                gangyi::AIResult recognition;
                recognition.content = Json{{"title", "隔离试卷"}, {"questions", Json::array({{
                    {"id", "q1"}, {"number", "1"}, {"stem", "说明材料中的因果关系"}, {"pageIndex", 0},
                    {"recognitionConfidence", 0.9}}})}}.dump();
                gangyi::examExplanationApplyModel(control, examId, "recognize", "seed-recognition", recognition, true, "seed-task", 0);
                gangyi::examExplanationAppendUserMessage(control, examId,
                    {{"requestId", "same-task-retry"}, {"text", "请解释这道题"}});
                submitted = gangyi::agentSubmit(control, access, {{"type", "exam_explanation"}, {"action", "chat"},
                    {"examId", examId}, {"requestId", "same-task-retry"}, {"text", "请解释这道题"}});
                gangyi::examExplanationSetTask(control, examId, submitted.at("id"), "ready", "same-task-retry");
            } else {
                submitted = gangyi::agentSubmit(control, access, {{"type", "adjust"}, {"requestId", "same-task-retry"}});
            }
            const auto taskId = submitted.at("id").get<std::string>();

            std::promise<void> oldEntered, newEntered, releaseOld, releaseNew;
            auto oldStarted = oldEntered.get_future();
            auto newStarted = newEntered.get_future();
            auto oldRelease = releaseOld.get_future();
            auto newRelease = releaseNew.get_future();
            std::exception_ptr oldException, newException;
            auto reply = [&](const std::string& message, const auto& sink) {
                gangyi::AIResult response;
                response.content = flow == "independent" ? message : flow == "exam" ?
                    Json{{"message", message}, {"artifacts", Json::array()}, {"currentQuestionId", "q1"}, {"state", "continue"}}.dump() :
                    Json{{"teaching", {{"helpType", "explanation"}}},
                    {"materialOrigin", "ai_supplement"}, {"message", message},
                    {"actions", Json::array()}, {"state", "waiting_student"}}.dump();
                response.model = "fixture-retry-ownership";
                response.finishReason = "stop";
                if (!sink(response.content)) throw gangyi::AIClientError("cancelled", "旧请求的正文已失去提交资格");
                return response;
            };
            gangyi::LearningAgent oldAgent(path.string(), [&](const auto&, const auto& sink) {
                if (cancelOnly) assert(sink("已经生成的中断正文"));
                oldEntered.set_value();
                assert(oldRelease.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
                if (lateError) throw gangyi::AIClientError("cancelled", "上一轮停止后的延迟网络错误");
                return reply("上一轮的迟到正文", sink);
            });
            gangyi::LearningAgent newAgent(path.string(), [&](const auto&, const auto& sink) {
                newEntered.set_value();
                assert(newRelease.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
                return reply("新一轮完整响应", sink);
            });
            std::thread oldWorker([&] {
                try {
                    gangyi::Database db;
                    db.open(path.string());
                    oldAgent.process(db, taskId);
                } catch (...) { oldException = std::current_exception(); }
            });
            assert(oldStarted.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
            std::string newerTaskId;
            std::string otherTaskId;
            if (clearAfterNewInput) {
                gangyi::agentControl(control, access, {{"command", "cancel"}, {"taskId", taskId}});
                const auto newer = gangyi::independentChatSend(control, access, {{"lessonId", "retry-lesson"},
                    {"text", "清空前新发送的问题"}, {"requestId", "newer-input"}, {"webEnabled", false}});
                newerTaskId = newer.at("task").at("id").get<std::string>();
                auto otherLesson = Json::parse(control.getClassroomActivity("retry-lesson")->payload);
                otherLesson["id"] = "other-retry-lesson";
                assert(control.upsert(gangyi::ClassroomActivity{"other-retry-lesson", "retry-course", "agent-lesson",
                    otherLesson.dump(), "2026-11-28", 0, 0}));
                otherTaskId = gangyi::independentChatSend(control, access, {{"lessonId", "other-retry-lesson"},
                    {"text", "另一会话需要保留的问题"}, {"requestId", "other-input"}, {"webEnabled", false}}).at("task").at("id");
            }
            if (clearRollback) {
                sqlite3* injector = nullptr;
                assert(sqlite3_open(path.string().c_str(), &injector) == SQLITE_OK);
                assert(sqlite3_exec(injector, "CREATE TRIGGER reject_clear BEFORE DELETE ON IndependentChatMessage "
                    "BEGIN SELECT RAISE(ABORT,'隔离清空失败'); END;", nullptr, nullptr, nullptr) == SQLITE_OK);
                assert(sqlite3_close(injector) == SQLITE_OK);
                bool failed = false;
                try { gangyi::independentChatClear(control, access, {{"lessonId", "retry-lesson"}}); }
                catch (const std::exception&) { failed = true; }
                assert(failed);
                assert(gangyi::agentView(control, access, taskId).at("status") == "running");
                assert(gangyi::independentChatView(control, access, "retry-lesson").at("messages").size() == 1);
                std::cout << "清空失败会回滚取消控制和正文删除。\n";
            }
            const auto cancelled = clearOnly ? gangyi::independentChatClear(control, access, {{"lessonId", "retry-lesson"}}) :
                gangyi::agentControl(control, access, {{"command", "cancel"}, {"taskId", taskId}});
            if (cancelOnly) {
                releaseOld.set_value();
                oldWorker.join();
                if (oldException) std::rethrow_exception(oldException);
                const auto stopped = gangyi::agentView(control, access, taskId);
                const auto chat = gangyi::independentChatView(control, access, "retry-lesson");
                assert(stopped.at("status") == "cancelled");
                if (clearOnly) {
                    if (!chat.at("messages").empty()) throw std::runtime_error("旧正文在清空聊天后被重新写回");
                    if (!newerTaskId.empty()) assert(gangyi::agentView(control, access, newerTaskId).at("status") == "cancelled");
                    if (!otherTaskId.empty()) {
                        assert(gangyi::agentView(control, access, otherTaskId).at("status") == "pending");
                        assert(gangyi::independentChatView(control, access, "other-retry-lesson").at("messages").size() == 1);
                    }
                    std::cout << (clearAfterNewInput ? "取消后又发送新问题再清空，所有旧执行均失去写入资格。\n" :
                        "清空聊天后，旧请求不能重新写回已清空正文。\n");
                    continue;
                }
                assert(chat.at("messages").size() == 2);
                assert(chat.at("messages").back().at("content") == "已经生成的中断正文");
                assert(chat.at("messages").back().at("status") == "cancelled");
                std::cout << "独立聊天只停止而不重试时，部分正文仍按中断状态保存。\n";
                continue;
            }
            const auto retried = gangyi::agentControl(control, access, {{"command", "retry"}, {"taskId", taskId}});
            assert(cancelled.at("status") == "cancelled" && retried.at("status") == "pending");
            assert(retried.at("id") == submitted.at("id"));
            std::thread newWorker([&] {
                try {
                    gangyi::Database db;
                    db.open(path.string());
                    newAgent.process(db, taskId);
                } catch (...) { newException = std::current_exception(); }
            });
            assert(newStarted.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
            const auto beforeOldReturn = gangyi::agentView(control, access, taskId);
            releaseOld.set_value();
            oldWorker.join();
            const auto afterOldReturn = gangyi::agentView(control, access, taskId);
            releaseNew.set_value();
            newWorker.join();
            const auto finished = gangyi::agentView(control, access, taskId);

            if (oldException) std::rethrow_exception(oldException);
            if (newException) std::rethrow_exception(newException);
            std::cout << flow << "的" << (lateError ? "旧错误" : "旧正文") << "晚到时，新一轮状态："
                      << afterOldReturn.at("status") << '\n';
            assert(beforeOldReturn.at("status") == "running");
            if (afterOldReturn.at("status") != "running" || afterOldReturn.contains("failure"))
                throw std::runtime_error("旧执行轮次覆盖了重试中的任务：" + afterOldReturn.value("error", "状态被改写"));
            assert(afterOldReturn.at("seq") == beforeOldReturn.at("seq"));
            assert(finished.at("status") == (flow == "learning" ? "waiting_student" : "ready"));
            const auto contents = flow == "independent" ? gangyi::independentChatView(control, access, "retry-lesson").dump() :
                flow == "exam" ? gangyi::examExplanationView(control, examId).dump() : finished.dump();
            assert(contents.find("新一轮完整响应") != std::string::npos);
            assert(contents.find("上一轮的迟到正文") == std::string::npos);
        }
    }
}
