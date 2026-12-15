#pragma once

#include <nlohmann/json.hpp>
#include <string>

namespace gangyi::application {

// 课程结构里每个主题依次回调 (阶段序号, 主题序号, 主题名)。
template <typename Callback>
void forEachTopic(const nlohmann::json& payload, Callback callback) {
    if (!payload.is_object()) return;
    const auto stages = payload.value("courseStructure", nlohmann::json::array());
    if (!stages.is_array()) return;
    int phaseIndex = 0;
    for (const auto& stage : stages) {
        ++phaseIndex;
        if (!stage.is_object()) continue;
        const auto items = stage.value("topics", nlohmann::json::array());
        if (!items.is_array()) continue;
        int topicIndex = 0;
        for (const auto& item : items) {
            ++topicIndex;
            if (item.is_string()) callback(phaseIndex, topicIndex, item.get<std::string>());
            else if (item.is_object()) callback(item.value("legacyPhaseIndex", phaseIndex), item.value("legacyTopicIndex", topicIndex), item.value("title", ""));
        }
    }
}

}  // namespace gangyi::application
