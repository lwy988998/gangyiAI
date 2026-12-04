#pragma once

#include "circulation_data.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>
#include <string>

namespace gangyi {

inline const nlohmann::json& circulationData() {
    static const auto value = nlohmann::json::parse(kCirculationJson);
    return value;
}

inline int circulationInteger(const nlohmann::json& value, int low, int high) {
    if (!value.is_number()) throw std::invalid_argument("循环步数和版本须为整数");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high || std::floor(number) != number)
        throw std::invalid_argument("循环步数或版本超出范围");
    return static_cast<int>(number);
}

inline nlohmann::json circulationNode(const std::string& id) {
    for (const auto& node : circulationData().at("nodes")) if (node.at("id") == id) return node;
    throw std::invalid_argument("循环结构未注册");
}

inline std::string circulationVesselId(const nlohmann::json& value) {
    if (!value.is_string()) throw std::invalid_argument("血管标识须为字符串");
    const auto id = value.get<std::string>();
    const auto node = circulationNode(id);
    if (node.at("kind") != "artery" && node.at("kind") != "vein")
        throw std::invalid_argument("比较只接受本模型注册的四类动静脉");
    return id;
}

inline nlohmann::json checkedCirculationConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "circulation_lab") throw std::invalid_argument("循环组件类型无效");
    circulationInteger(source.value("schemaVersion", Json(1)), 1, 1);
    if (source.value("datasetId", Json(kCirculationId)) != kCirculationId) throw std::invalid_argument("循环资料版本不符");
    return {{"type", "circulation_lab"}, {"schemaVersion", 1}, {"datasetId", kCirculationId},
        {"step", circulationInteger(source.value("step", Json(0)), 0, 20)},
        {"selectedVesselId", circulationVesselId(source.value("selectedVesselId", Json("pulmonary_artery")))},
        {"comparisonVesselId", circulationVesselId(source.value("comparisonVesselId", Json("pulmonary_vein")))}};
}

inline nlohmann::json checkedCirculationObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    checkedCirculationConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 5 || !state.contains("schemaVersion") || !state.contains("contentVersion") ||
        !state.contains("step") || !state.contains("selectedVesselId") || !state.contains("comparisonVesselId"))
        throw std::invalid_argument("循环状态缺失或含固定路线、含氧量、结果、成绩");
    circulationInteger(state.at("schemaVersion"), 1, 1);
    circulationInteger(state.at("contentVersion"), version, version);
    const int step = circulationInteger(state.at("step"), 0, 20);
    const auto selected = circulationNode(circulationVesselId(state.at("selectedVesselId")));
    const auto comparison = circulationNode(circulationVesselId(state.at("comparisonVesselId")));
    const auto& nodes = circulationData().at("nodes");
    const auto current = nodes.at(static_cast<std::size_t>(step % 10));
    Json walked = Json::array();
    for (int index = 0; index < step; ++index) walked.push_back({{"from", nodes.at(static_cast<std::size_t>(index % 10)).at("id")},
        {"to", nodes.at(static_cast<std::size_t>((index + 1) % 10)).at("id")}});
    // 步数只是路线展示序号，不对应心动周期、血液质点速度或生理测量。
    Json result = state;
    result["datasetId"] = kCirculationId;
    result["currentNode"] = current;
    result["nextNode"] = circulationNode(current.at("nextId").get<std::string>());
    result["completedSchematicLoops"] = step / 10;
    result["withinLoopStep"] = step % 10;
    result["walkedEdges"] = walked;
    result["selectedVessel"] = selected;
    result["comparisonVessel"] = comparison;
    result["sameVesselKind"] = selected.at("kind") == comparison.at("kind");
    result["sameFlowDirection"] = selected.at("direction") == comparison.at("direction");
    result["sameRelativeOxygen"] = selected.at("relativeOxygen") == comparison.at("relativeOxygen");
    result["vesselKindBasis"] = "flow_direction_relative_to_heart";
    result["oxygenationDefinesVesselKind"] = false;
    result["model"] = circulationData().at("model");
    result["sourceUrls"] = circulationData().at("sourceUrls");
    result["bloodOxygenPercent"] = nullptr;
    result["elapsedPhysiologicalSeconds"] = nullptr;
    result["kind"] = "exploration";
    result["scoringEligible"] = false;
    result["inputSource"] = "browser_report";
    result["resultSource"] = "program_lookup_and_path_replay";
    result["dataKind"] = "textbook_based_schematic_not_measurement";
    return result;
}

} // namespace gangyi
