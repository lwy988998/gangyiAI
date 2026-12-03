#pragma once

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace gangyi {

inline int ecologyInteger(const nlohmann::json& value, int low, int high) {
    if (!value.is_number_integer() || value < low || value > high)
        throw std::invalid_argument("生态模型参数须为范围内整数");
    return value.get<int>();
}

inline nlohmann::json checkedEcologyConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "ecology_lab" ||
        ecologyInteger(source.value("schemaVersion", Json(1)), 1, 1) != 1)
        throw std::invalid_argument("生态模型类型或协议版本无效");
    const auto levels = ecologyInteger(source.value("levels", Json(3)), 2, 5);
    const auto energy = ecologyInteger(source.value("producerEnergy", Json(10000)), 0, 1000000);
    Json rates = source.value("transferPercents", Json::array());
    if (!source.contains("transferPercents")) for (int i = 1; i < levels; ++i) rates.push_back(10);
    if (!rates.is_array() || rates.size() != static_cast<std::size_t>(levels - 1))
        throw std::invalid_argument("传递效率数量须比营养级数量少一项");
    for (const auto& rate : rates) ecologyInteger(rate, 0, 100);
    return {{"type", "ecology_lab"}, {"schemaVersion", 1}, {"levels", levels},
            {"producerEnergy", energy}, {"transferPercents", rates}};
}

inline nlohmann::json checkedEcologyObservation(const nlohmann::json& source,
                                               const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedEcologyConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 4 ||
        ecologyInteger(state.at("schemaVersion"), 1, 1) != 1 ||
        !state.at("contentVersion").is_number_integer() || state.at("contentVersion") != version ||
        !state.contains("producerEnergy") || !state.contains("transferPercents"))
        throw std::invalid_argument("生态探索状态已过期或包含额外结果、配置、分数");
    auto input = config;
    input["producerEnergy"] = state.at("producerEnergy");
    input["transferPercents"] = state.at("transferPercents");
    const auto checked = checkedEcologyConfig(input);
    Json energies = Json::array(), notTransferred = Json::array();
    double energy = checked.at("producerEnergy").get<double>();
    energies.push_back(energy);
    for (const auto& rate : checked.at("transferPercents")) {
        const double next = energy * rate.get<double>() / 100;
        // 差额可能涉及未摄食、排遗和呼吸等路径，不能全部写成热损失。
        notTransferred.push_back(energy - next);
        energies.push_back(next); energy = next;
    }
    Json result = state;
    result["energies"] = energies; result["notTransferred"] = notTransferred;
    result["levels"] = checked.at("levels"); result["energyUnit"] = "kJ/(m²·年)";
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    result["dataKind"] = "illustrative_not_observed";
    result["model"] = "single_chain_assumed_trophic_transfer";
    result["sourceUrl"] = "https://openstax.org/books/biology-2e/pages/46-2-energy-flow-through-ecosystems";
    return result;
}

} // namespace gangyi
