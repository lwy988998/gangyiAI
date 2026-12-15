#include "http/routes.hpp"
#include "application/course_access.hpp"
#include "application/learning_actions.hpp"
#include "application/course_topics.hpp"
#include "http/request.hpp"
#include "agent_curriculum.hpp"
#include "agent_lessons.hpp"
#include "classroom_service.hpp"
#include "course_service.hpp"
#include "deep_course.hpp"
#include "exam_explanation.hpp"
#include "learning_library.hpp"
#include "page_renderer.hpp"

#include <algorithm>
#include <stdexcept>

namespace gangyi::http {

void registerPageRoutes(App& app, Database& db) {
    CROW_ROUTE(app, "/")([] {
        crow::response response(gangyi::renderHomePage());
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });

    CROW_ROUTE(app, "/plan")([&db](const crow::request& req) {
        const char* goal = req.url_params.get("goal");
        const char* mode = req.url_params.get("mode");
        const char* courseId = req.url_params.get("courseId");
        const char* anonymousId = req.url_params.get("anonymousId");
        // 访问记录只用于最近课程排序，不作为掌握度证据。
        try {
            if (courseId && *courseId && application::isActiveOrUnspecified(db, courseId))
                application::recordInteraction(db, "course-visit", nlohmann::json::object(), courseId);
        } catch (...) { /* 记录暂时不可用时，仍允许打开课程。 */ }
        crow::response response(gangyi::renderPlanPage(goal ? goal : "", mode ? mode : "deep",
            courseId ? courseId : "", anonymousId ? anonymousId : ""));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });

    // /phase 阶段页：从 courseId 课程快照 SSR 渲染阶段与主题网格
    CROW_ROUTE(app, "/phase")([&db](const crow::request& req) {
        const char* courseIdP = req.url_params.get("courseId");
        const char* anonymousIdP = req.url_params.get("anonymousId");
        const char* goalP = req.url_params.get("goal");
        const char* modeP = req.url_params.get("mode");
        const char* phaseIndexP = req.url_params.get("phaseIndex");
        const char* phaseNameP = req.url_params.get("phaseName");
        std::string courseId = courseIdP ? courseIdP : "";
        std::string anonymousId = anonymousIdP ? anonymousIdP : "";
        std::string goal = goalP ? goalP : "";
        std::string mode = modeP && *modeP ? modeP : "";
        std::string phaseIndex = phaseIndexP ? phaseIndexP : "1";
        std::string phaseName = phaseNameP ? phaseNameP : "";
        nlohmann::json plan = nlohmann::json::object();
        nlohmann::json card = nlohmann::json::object();
        if (!courseId.empty() && application::isActiveOrUnspecified(db, courseId)) {
            if (const auto found = gangyi::getCourseWithSnapshot(db, courseId)) {
                if (found->payload.is_object()) plan = found->payload;
                if (goal.empty()) goal = found->course.goal;
                if (mode.empty()) mode = found->course.mode;
                const auto stages = plan.value("courseStructure", nlohmann::json::array());
                int selected = 0;
                try { selected = std::max(0, std::stoi(phaseIndex) - 1); } catch (...) { /* 无效显示序号回到第一阶段。 */ }
                if (selected >= 0 && selected < static_cast<int>(stages.size())) {
                    int displayIndex = 0;
                    for (const auto& item : stages.at(selected).value("topics", nlohmann::json::array())) {
                        ++displayIndex;
                        const int legacyPhase = item.is_object() ? item.value("legacyPhaseIndex", selected + 1) : selected + 1;
                        const int legacyTopic = item.is_object() ? item.value("legacyTopicIndex", displayIndex) : displayIndex;
                        const auto saved = db.findLearningCardProgress(courseId, legacyPhase, legacyTopic);
                        if (saved) card[std::to_string(displayIndex)] = saved->status;
                    }
                }
            }
        }
        if (mode.empty()) mode = "deep";
        crow::response response(gangyi::renderPhasePage(courseId, anonymousId, goal, mode, phaseIndex, phaseName,
            gangyi::publicCoursePayload(plan), card));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });

    // 三个课堂页面共用已保存课时；旧索引只做身份解析。
    const auto classroomPage = [&db](const crow::request& req, const std::string& view) {
        try {
            const auto scope = questionRequestBody(req);
            const std::string target = req.url_params.get("review") ? "practice" : view;
            std::string courseId = scope.value("courseId", "");
            const auto reviewId = scope.value("reviewId", "");
            if (!reviewId.empty() && scope.value("lessonId", "").empty()) {
                const auto review = gangyi::agentScheduledReview(db, application::localAgentAccess(db), courseId, reviewId);
                if (!review.empty()) {
                    if (review.contains("completedLessonId")) {
                        crow::response response(302);
                        response.set_header("Location", "/practice?lessonId=" +
                            queryValue(review.at("completedLessonId").get<std::string>()));
                        return response;
                    }
                    if (!review.at("available").get<bool>())
                        return crow::response(409, "请在复习到期后从待复习清单打开。");
                    crow::response response(302);
                    const auto revision = review.value("basisRevision", "").substr(0, 16);
                    response.set_header("Location", "/agent-prepare.html?courseId=" + queryValue(courseId) +
                        "&review=0&reviewId=" + queryValue(reviewId) +
                        "&requestId=" + queryValue("prepare-" + reviewId + "-" + review.at("basisStatus").get<std::string>() +
                            (revision.empty() ? "" : "-" + revision)));
                    return response;
                }
            }
            if (!scope.value("lessonId", "").empty())
                courseId = gangyi::agentLessonView(db, application::localAgentAccess(db), scope.at("lessonId")).at("courseId");
            if (!courseId.empty() && gangyi::deepCourseEnabled(db, courseId)) {
                crow::response response(gangyi::renderDeepCoursePage());
                response.set_header("Content-Type", "text/html; charset=utf-8"); return response;
            }
            if (!scope.value("lessonId", "").empty()) {
                gangyi::agentLessonView(db, application::localAgentAccess(db), scope.at("lessonId"));
                if (target != view) { crow::response response(302); response.set_header("Location", "/practice?" + req.raw_url.substr(req.raw_url.find('?') + 1)); return response; }
                crow::response response(gangyi::renderClassroomPage(view));
                response.set_header("Content-Type", "text/html; charset=utf-8"); return response;
            }
            const auto saved = gangyi::agentLegacyLesson(db, application::localAgentAccess(db), scope);
            crow::response response(302);
            if (!saved.empty()) response.set_header("Location", "/" + target + "?lessonId=" + saved.at("lessonId").get<std::string>() +
                (req.raw_url.find('?') == std::string::npos ? std::string() : "&" + req.raw_url.substr(req.raw_url.find('?') + 1)));
            else response.set_header("Location", "/agent-prepare.html?" + (req.raw_url.find('?') == std::string::npos ? std::string() : req.raw_url.substr(req.raw_url.find('?') + 1)) + "&view=" + target);
            return response;
        } catch (const std::exception&) {
            crow::response response(409, "课堂入口已失效，请返回课程选择知识点，或让 AI 重新备课。");
            response.set_header("Content-Type", "text/plain; charset=utf-8"); return response;
        }
    };
    CROW_ROUTE(app, "/learn")([classroomPage](const crow::request& req) { return classroomPage(req, "learn"); });
    CROW_ROUTE(app, "/practice")([classroomPage](const crow::request& req) { return classroomPage(req, "practice"); });
    CROW_ROUTE(app, "/summary")([classroomPage](const crow::request& req) { return classroomPage(req, "summary"); });

    CROW_ROUTE(app, "/learn/next")([&db](const crow::request& req) {
        crow::response response(302);
        if (const char* id = req.url_params.get("id")) {
            if (const auto row = db.getClassroomActivity(std::string("next-preparation:") + id)) {
                const auto saved = nlohmann::json::parse(row->payload, nullptr, false);
                if (saved.is_object() && saved.value("status", "") == "ready" && saved.value("classroomUrl", "").rfind("/learn?", 0) == 0) {
                    response.set_header("Location", saved.at("classroomUrl").get<std::string>()); return response;
                }
                response.set_header("Location", "/agent-prepare.html?courseId=" + queryValue(row->courseId)); return response;
            }
        }
        response.set_header("Location", "/agent-prepare.html" + (req.raw_url.find('?') == std::string::npos ? std::string() : req.raw_url.substr(req.raw_url.find('?'))));
        return response;
    });

    CROW_ROUTE(app, "/ask")([&db](const crow::request& req) {
        const char* question = req.url_params.get("question");
        const auto* source = req.url_params.get("sourceId");
        const auto* snapshot = req.url_params.get("snapshotId");
        const auto* examQuestion = req.url_params.get("examQuestion");
        nlohmann::json material;
        int status = 200;
        if (source || snapshot || examQuestion) {
            std::string backHref = examQuestion ? "/exam-explanations" : "/my-ai/library";
            try {
                if (examQuestion && (source || snapshot)) throw std::invalid_argument("请只选择一份材料或一道试卷题");
                const auto course = req.url_params.get("courseId") ? req.url_params.get("courseId") : "";
                const auto ref = examQuestion ? nlohmann::json::parse(examQuestion) :
                    nlohmann::json{{"sourceId", source ? source : ""}, {"snapshotId", snapshot ? snapshot : ""}};
                if (examQuestion && ref.is_object() && ref.value("examId", nlohmann::json()).is_string() &&
                    ref.at("examId").get_ref<const std::string&>().size() <= 160)
                    backHref += "?id=" + queryValue(ref.at("examId").get<std::string>());
                db.readSnapshot([&] {
                    const auto access = application::localAgentAccess(db);
                    if (*course && std::find(access.courseIds.begin(), access.courseIds.end(), course) == access.courseIds.end())
                        throw std::invalid_argument("无权访问课程");
                    if (examQuestion) {
                        material = gangyi::examTeachingQuestion(db, ref);
                        material["examQuestion"] = ref;
                        material["conversationId"] = gangyi::examTeachingConversationId(access.scopeId, course, ref);
                        material["backHref"] = backHref;
                    } else {
                        const auto prepared = gangyi::libraryTeachingMaterial(db, course, ref);
                        material = ref; material["title"] = prepared.at("title");
                        material["conversationId"] = gangyi::libraryTeachingConversationId(access.scopeId, course, ref);
                    }
                    material["courseId"] = course;
                });
            } catch (const std::exception&) {
                status = 404;
                material = {{"error", examQuestion ? "这道题无法继续使用。请回到试卷核对题干、页码和当前版本。" :
                    "无法使用这份原文。请返回资料库打开一个可用的原文版本。"}, {"backHref", backHref}};
            }
        }
        crow::response response(status, gangyi::renderAskPage(status == 200 && material.is_null() && question ? question : "", material));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });

    const auto reviewPage = [&db](int status, const std::string& error = "") {
        auto view = application::yesterdayReviewWindow();
        db.readSnapshot([&] { view["lessons"] = gangyi::agentReviewLessons(db, application::localAgentAccess(db), view); });
        crow::response response(status, gangyi::renderYesterdayReviewPage(view, error));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    };
    CROW_ROUTE(app, "/review-yesterday")([reviewPage] { return reviewPage(200); });
    CROW_ROUTE(app, "/review-yesterday/start").methods(crow::HTTPMethod::POST)([&db, reviewPage](const crow::request& req) {
        try {
            const auto* id = req.url_params.get("lessonId");
            const auto* date = req.url_params.get("date");
            const auto window = application::yesterdayReviewWindow();
            if (!id || !date || window.at("date") != date) throw std::invalid_argument("日期已变化，请重新选择要复习的课时");
            const auto access = application::localAgentAccess(db);
            const auto entries = gangyi::agentReviewLessons(db, access, window);
            const auto entry = std::find_if(entries.begin(), entries.end(), [&](const auto& item) { return item.at("id") == id; });
            if (entry == entries.end()) throw std::invalid_argument("这节课没有可用的昨日记录，请重新选择");
            gangyi::agentSubmit(db, access, {{"type", "chat"}, {"courseId", entry->at("courseId")}, {"lessonId", id},
                {"requestId", "review-yesterday:" + std::string(date) + ":" + id}, {"yesterdayReview", window},
                {"text", "请带我复习昨天这节课。先用已有记录找到一个值得回顾的知识点，让我独立回忆或解一道针对题。"}},
                gangyi::AgentSubmissionOrigin::yesterdayReview);
            crow::response response(303);
            response.set_header("Location", entry->at("href").get<std::string>());
            response.set_header("Cache-Control", "no-store");
            return response;
        } catch (const std::exception& error) { return reviewPage(409, error.what()); }
    });

    CROW_ROUTE(app, "/current-course")([&db] {
        if (const auto course = gangyi::currentCourseForIdentity(db)) {
            crow::response response(302);
            response.set_header("Location", "/plan?courseId=" + course->id);
            response.set_header("Cache-Control", "no-store");
            return response;
        }
        const bool hasCourses = !gangyi::listCoursesForIdentity(db, "", "", 1, 0).empty();
        crow::response response(gangyi::renderCurrentCourseEmptyPage(hasCourses));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    CROW_ROUTE(app, "/my-courses")([&db](const crow::request& req) {
        const std::string anonymousId = requestAnonymousId(req);
        const auto courses = gangyi::listCoursesForIdentity(db, "", "", 100, 0);
        nlohmann::json list = nlohmann::json::array();
        nlohmann::json dueReviews = nlohmann::json::array();
        int totalTopics = 0, doneTopics = 0, dueTotal = 0;
        for (const auto& c : courses) {
            const std::string title = c.title.empty() ? (c.goal.empty() ? c.id : c.goal) : c.title;
            int courseTotal = 0, courseDone = 0;
            if (const auto found = gangyi::getCourseWithSnapshot(db, c.id)) {
                application::forEachTopic(found->payload, [&](int phaseIndex, int topicIndex, const std::string&) {
                    ++courseTotal;
                    const auto progress = db.findLearningCardProgress(c.id, phaseIndex, topicIndex);
                    if (progress && progress->status == "completed") ++courseDone;
                });
            }
            int courseDue = 0;
            try {
                for (const auto& review : gangyi::dueReviews(db, c.id, application::todayDate())) {
                    ++courseDue;
                    std::string reviewHref = "/learn?courseId=" + queryValue(c.id) +
                        "&phaseIndex=" + std::to_string(review.value("phaseIndex", 0)) +
                        "&topicIndex=" + std::to_string(review.value("topicIndex", 0)) +
                        "&review=" + std::to_string(review.value("day", 0));
                    const std::string reviewId = review.value("reviewId", std::string());
                    std::string basis, sourceHref;
                    if (review.contains("evidenceIds")) {
                        const auto detail = gangyi::agentScheduledReview(db, application::localAgentAccess(db), c.id, reviewId);
                        const auto state = detail.value("basisStatus", "");
                        basis = state == "verified" ? "依据 " + std::to_string(detail.at("evidence").size()) + " 条历史作答" :
                            state == "changed" ? "依据已更新，备课时重新核对" : "先摸底";
                        if (state == "verified")
                            sourceHref = "/learn?lessonId=" + queryValue(detail.at("lessonId").get<std::string>());
                    }
                    if (!reviewId.empty()) reviewHref += "&reviewId=" + queryValue(reviewId);
                    dueReviews.push_back({{"course", title},
                        {"title", review.value("title", std::string("到期复习"))},
                        {"due", review.value("due", std::string())},
                        {"href", reviewHref}, {"basis", basis}, {"sourceHref", sourceHref}});
                }
            } catch (...) {}
            totalTopics += courseTotal;
            doneTopics += courseDone;
            dueTotal += courseDue;
            list.push_back({{"courseId", c.id}, {"title", title}, {"goal", c.goal}, {"mode", c.mode},
                {"pedagogy", gangyi::deepCourseEnabled(db, c.id) ? "deep-v1" : "quick"},
                {"source", c.source}, {"createdAt", c.createdAt}, {"updatedAt", c.updatedAt},
                {"status", "generated"}, {"totalTopics", courseTotal}, {"doneTopics", courseDone},
                {"percent", courseTotal > 0 ? courseDone * 100 / courseTotal : 0},
                {"dueCount", courseDue}});
        }
        crow::response response(gangyi::renderMyCoursesPage({{"courses", list}, {"anonymousId", anonymousId},
            {"dueReviews", dueReviews},
            {"stats", {{"total", static_cast<int>(courses.size())}, {"totalTopics", totalTopics},
                {"doneTopics", doneTopics}, {"due", dueTotal},
                {"percent", totalTopics > 0 ? doneTopics * 100 / totalTopics : 0}}}}));
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });

    CROW_ROUTE(app, "/startup")([] {
        crow::response response(gangyi::renderStartupPage());
        response.set_header("Content-Type", "text/html; charset=utf-8");
        return response;
    });
}

}  // namespace gangyi::http
