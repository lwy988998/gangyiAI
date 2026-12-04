#pragma once

#include "lewis_molecules_data.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace gangyi {

inline const nlohmann::json& lewisMoleculesData() {
    static const auto data = nlohmann::json::parse(kLewisMoleculesJson);
    return data;
}

inline int lewisInteger(const nlohmann::json& value, int low, int high) {
    if (!value.is_number()) throw std::invalid_argument("电子对与原子索引须为整数");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high || std::floor(number) != number)
        throw std::invalid_argument("电子对或原子索引超出范围");
    return static_cast<int>(number);
}

inline const nlohmann::json& lewisMolecule(const std::string& id) {
    for (const auto& molecule : lewisMoleculesData().at("molecules"))
        if (molecule.at("id") == id) return molecule;
    throw std::invalid_argument("未注册的中性分子");
}

inline nlohmann::json checkedLewisCounts(const nlohmann::json& values, std::size_t count, int max) {
    if (!values.is_array() || values.size() != count)
        throw std::invalid_argument("电子对数组与本分子的原子或连接不符");
    auto result = nlohmann::json::array();
    for (const auto& value : values) result.push_back(lewisInteger(value, 0, max));
    return result;
}

inline nlohmann::json checkedLewisConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "lewis_lab")
        throw std::invalid_argument("Lewis组件类型无效");
    lewisInteger(source.value("schemaVersion", Json(1)), 1, 1);
    if (source.value("datasetId", Json(kLewisMoleculesId)) != kLewisMoleculesId)
        throw std::invalid_argument("Lewis资料版本不符");
    const auto id = source.value("moleculeId", std::string("h2o"));
    const auto& molecule = lewisMolecule(id);
    return {{"type", "lewis_lab"}, {"schemaVersion", 1}, {"datasetId", kLewisMoleculesId}, {"moleculeId", id},
        {"initialBondOrders", checkedLewisCounts(source.value("initialBondOrders", molecule.at("bondOrders")), molecule.at("bonds").size(), 3)},
        {"initialLonePairs", checkedLewisCounts(source.value("initialLonePairs", molecule.at("lonePairs")), molecule.at("atoms").size(), 4)}};
}

inline nlohmann::json checkedLewisObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedLewisConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 5 || !state.contains("schemaVersion") ||
        !state.contains("contentVersion") || !state.contains("bondOrders") || !state.contains("lonePairs") || !state.contains("selectedAtom"))
        throw std::invalid_argument("Lewis状态缺失或包含固定配置、结果或分数");
    lewisInteger(state.at("schemaVersion"), 1, 1); lewisInteger(state.at("contentVersion"), version, version);
    const auto moleculeId = config.at("moleculeId").get<std::string>();
    const auto& molecule = lewisMolecule(moleculeId);
    const auto bonds = checkedLewisCounts(state.at("bondOrders"), molecule.at("bonds").size(), 3);
    const auto lone = checkedLewisCounts(state.at("lonePairs"), molecule.at("atoms").size(), 4);
    const int selected = lewisInteger(state.at("selectedAtom"), 0, static_cast<int>(lone.size()) - 1);
    std::vector<int> bondSums(lone.size(), 0);
    int sharedPairs = 0, lonePairTotal = 0, expected = 0, formalTotal = 0;
    for (std::size_t index = 0; index < bonds.size(); ++index) {
        const int pairs = bonds.at(index); sharedPairs += pairs;
        bondSums.at(molecule.at("bonds").at(index).at(0).get<std::size_t>()) += pairs;
        bondSums.at(molecule.at("bonds").at(index).at(1).get<std::size_t>()) += pairs;
    }
    auto atoms = Json::array(); bool allShells = true, separation = false;
    for (std::size_t index = 0; index < lone.size(); ++index) {
        const auto symbol = molecule.at("atoms").at(index).at(0).get<std::string>();
        const int valence = lewisMoleculesData().at("valenceElectrons").at(symbol), pairs = lone.at(index);
        const int around = 2 * (pairs + bondSums.at(index)), target = symbol == "H" ? 2 : 8;
        const int charge = valence - 2 * pairs - bondSums.at(index);
        expected += valence; lonePairTotal += pairs; formalTotal += charge;
        allShells = allShells && around == target; separation = separation || charge != 0;
        atoms.push_back({{"index", index}, {"symbol", symbol}, {"valenceElectrons", valence}, {"lonePairs", pairs},
            {"sharedPairsAround", bondSums.at(index)}, {"shellElectrons", around}, {"targetShellElectrons", target},
            {"shellStatus", around < target ? "under" : around > target ? "over" : "met"}, {"formalCharge", charge}});
    }
    const int used = 2 * (sharedPairs + lonePairTotal);
    Json result = state;
    result["datasetId"] = kLewisMoleculesId; result["moleculeId"] = config.at("moleculeId");
    result["formula"] = molecule.at("formula"); result["atoms"] = atoms; result["selectedAtomFacts"] = atoms.at(selected);
    result["expectedValenceElectrons"] = expected; result["assignedElectrons"] = used;
    result["electronDifference"] = used - expected; result["sharedPairs"] = sharedPairs; result["lonePairTotal"] = lonePairTotal;
    result["formalChargeSum"] = formalTotal; result["hasFormalChargeSeparation"] = separation;
    result["electronBudgetBalanced"] = used == expected; result["allShellTargetsMet"] = allShells;
    // 只核对记账条件，不宣称分子存在、稳定、唯一或真实电子云分布。
    result["lewisBookkeepingConsistent"] = used == expected && allShells;
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    result["model"] = "registered_neutral_lewis_electron_pairs";
    result["sourceUrls"] = lewisMoleculesData().at("sourceUrls");
    return result;
}

} // namespace gangyi
