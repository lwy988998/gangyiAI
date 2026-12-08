#ifdef NDEBUG
#undef NDEBUG
#endif
#include "interactive_energy.hpp"
#include <cassert>
#include <iostream>

int main() {
    using Json = nlohmann::json;
    const auto config = gangyi::checkedEnergyConfig({{"type", "energy_lab"}});
    Json state = {{"schemaVersion", 1}, {"contentVersion", 3}, {"massKg", 2},
                  {"heightM", 0}, {"nonConservativeWorkJ", 0}};
    const auto observe = [&](const Json& current) { return gangyi::checkedEnergyObservation(config, current, 3); };
    auto value = observe(state);
    assert(std::abs(value.at("kineticJ").get<double>() - 196) < 1e-10);
    assert(std::abs(value.at("speedMps").get<double>() - 14) < 1e-10);
    assert(!value.at("scoringEligible").get<bool>());
    state["massKg"] = 4;
    value = observe(state);
    assert(std::abs(value.at("kineticJ").get<double>() - 392) < 1e-10);
    assert(std::abs(value.at("speedMps").get<double>() - 14) < 1e-10);
    state["massKg"] = 2; state["nonConservativeWorkJ"] = -196;
    value = observe(state);
    assert(value.at("energyFeasible") == true && value.at("speedMps") == 0);
    state["nonConservativeWorkJ"] = -197;
    value = observe(state);
    assert(value.at("energyFeasible") == false && value.at("speedMps").is_null() && value.at("kineticJ").is_null());
    assert(std::abs(value.at("energyDeficitJ").get<double>() - 1) < 1e-10);
    // 改变零势能参考只改变势能和机械能数值，不改变速率与预算条件。
    state["nonConservativeWorkJ"] = 20; state["heightM"] = -5;
    auto reference = config; reference["zeroHeightM"] = 100;
    const auto shifted = gangyi::checkedEnergyObservation(reference, state, 3);
    value = observe(state);
    assert(shifted.at("speedMps") == value.at("speedMps"));
    assert(shifted.at("candidatePotentialJ").get<double>() < 0);
    assert(std::abs(value.at("balanceResidualJ").get<double>()) < 1e-10);
    const auto rejects = [&](Json bad, bool configuration = false) {
        bool rejected = false;
        try { if (configuration) gangyi::checkedEnergyConfig(bad); else observe(bad); }
        catch (const std::exception&) { rejected = true; }
        assert(rejected);
    };
    auto bad = state; bad["contentVersion"] = 2; rejects(bad);
    bad = state; bad["gravityMps2"] = 9.8; rejects(bad);
    bad = state; bad["speedMps"] = 100; rejects(bad);
    bad = state; bad["massKg"] = true; rejects(bad);
    bad = state; bad["massKg"] = 0; rejects(bad);
    bad = state; bad["heightM"] = 1001; rejects(bad);
    bad = config; bad["gravityMps2"] = -9.8; rejects(bad, true);
    bad = config; bad["initialSpeedMps"] = -1; rejects(bad, true);
    std::cout << "能量预算、参考高度、不可行条件与状态拒绝检查通过\n";
}
