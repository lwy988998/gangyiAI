#include "interactive_lewis.hpp"
#include <cassert>
#include <iostream>
#include <map>
#include <random>

using Json = nlohmann::json;

int main() {
    const auto rejected = [](auto call) { bool failed = false; try { call(); } catch (const std::exception&) { failed = true; } assert(failed); };
    const std::map<std::string, int> totals = {{"h2", 2}, {"n2", 10}, {"o2", 12}, {"h2o", 8}, {"nh3", 8}, {"ch4", 8}, {"co2", 16}};
    std::mt19937 random(20261204);
    for (const auto& [id, expected] : totals) {
        const auto config = gangyi::checkedLewisConfig({{"type", "lewis_lab"}, {"moleculeId", id}});
        Json state = {{"schemaVersion", 1}, {"contentVersion", 3}, {"bondOrders", config.at("initialBondOrders")},
            {"lonePairs", config.at("initialLonePairs")}, {"selectedAtom", 0}};
        auto value = gangyi::checkedLewisObservation(config, state, 3);
        assert(value.at("expectedValenceElectrons") == expected && value.at("assignedElectrons") == expected);
        assert(value.at("lewisBookkeepingConsistent") == true && value.at("formalChargeSum") == 0);
        assert(value.at("hasFormalChargeSeparation") == false && value.at("scoringEligible") == false);
        for (int sample = 0; sample < 500; ++sample) {
            for (auto& count : state["bondOrders"]) count = random() % 4;
            for (auto& count : state["lonePairs"]) count = random() % 5;
            value = gangyi::checkedLewisObservation(config, state, 3);
            assert(value.at("formalChargeSum").get<int>() == expected - value.at("assignedElectrons").get<int>());
            for (const auto& atom : value.at("atoms")) {
                assert(atom.at("shellElectrons").get<int>() == 2 * (atom.at("lonePairs").get<int>() + atom.at("sharedPairsAround").get<int>()));
                assert(atom.at("targetShellElectrons") == (atom.at("symbol") == "H" ? 2 : 8));
            }
        }
    }
    Json config = {{"type", "lewis_lab"}, {"moleculeId", "co2"}};
    Json state = {{"schemaVersion", 1}, {"contentVersion", 1}, {"bondOrders", {1, 3}}, {"lonePairs", {0, 3, 1}}, {"selectedAtom", 1}};
    const auto separated = gangyi::checkedLewisObservation(config, state, 1);
    // 合乎这两项记账条件不等于唯一或最稳定结构；不能把非零形式电荷一律判错。
    assert(separated.at("lewisBookkeepingConsistent") == true && separated.at("hasFormalChargeSeparation") == true);
    assert(separated.at("selectedAtomFacts").at("formalCharge") == -1);
    auto bad = state; bad["moleculeId"] = "h2"; rejected([&] { gangyi::checkedLewisObservation(config, bad, 1); });
    bad = state; bad["bondOrders"] = {true, 3}; rejected([&] { gangyi::checkedLewisObservation(config, bad, 1); });
    bad = state; bad["lonePairs"] = {0, 3}; rejected([&] { gangyi::checkedLewisObservation(config, bad, 1); });
    bad = state; bad["selectedAtom"] = 3; rejected([&] { gangyi::checkedLewisObservation(config, bad, 1); });
    rejected([&] { gangyi::checkedLewisObservation(config, state, 2); });
    rejected([&] { gangyi::checkedLewisConfig({{"type", "lewis_lab"}, {"moleculeId", "arbitrary"}}); });
    state["bondOrders"] = {0, 0}; state["lonePairs"] = {0, 0, 0};
    const auto empty = gangyi::checkedLewisObservation(config, state, 1);
    assert(empty.at("assignedElectrons") == 0 && empty.at("electronDifference") == -16);
    assert(empty.at("allShellTargetsMet") == false && empty.at("lewisBookkeepingConsistent") == false);
    std::cout << "七种分子、3500组电子记账不变量、形式电荷分离及无效状态拒绝通过\n";
}
