#pragma once

#include "learning_agent.hpp"

namespace gangyi::application {

// 读写均以本机档案为准，访问范围由数据库中的活动课程决定。
AgentAccess localAgentAccess(Database& db);
AgentJson localAgentView(Database& db, const std::string& taskId = {}, int afterSeq = 0);
AgentJson submitClassroomBatch(Database& db, const AgentAccess& access, AgentJson body);
AgentJson studyPlanAgentAction(Database& db, AgentJson body, const std::string& action);
void recordInteraction(Database& db, const std::string& kind, const AgentJson& payload,
                       const std::string& courseId = {}, const std::string& conversationId = {});

std::string nowIso8601();
std::string todayDate();
AgentJson yesterdayReviewWindow();

}  // namespace gangyi::application
