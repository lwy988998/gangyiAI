#include "interactive_ecology.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using Json = nlohmann::json;
    const Json config = {{"type", "ecology_lab"}, {"levels", 3}, {"transferPercents", {10, 20}}};
    Json state = {{"schemaVersion", 1}, {"contentVersion", 1}, {"producerEnergy", 10000}, {"transferPercents", {10, 20}}};
    const auto observed = gangyi::checkedEcologyObservation(config, state, 1);
    assert(observed.at("energies") == Json::array({10000.0, 1000.0, 200.0}));
    assert(observed.at("notTransferred") == Json::array({9000.0, 800.0}));
    assert(!observed.at("scoringEligible").get<bool>());
    for (int rate : {0, 1, 10, 20, 50, 100}) {
        state["transferPercents"] = {rate, rate};
        const auto value = gangyi::checkedEcologyObservation(config, state, 1);
        double accounted = value.at("energies").back();
        for (const auto& loss : value.at("notTransferred")) {
            assert(loss.get<double>() >= 0); accounted += loss.get<double>();
        }
        assert(std::abs(accounted - 10000) < 1e-7);
    }
    for (const auto& patch : Json::array({Json{{"contentVersion",2}}, Json{{"score",100}},
            Json{{"levels",5}}, Json{{"energies",{1,2,3}}}, Json{{"producerEnergy",-1}},
            Json{{"transferPercents",{101,10}}}, Json{{"transferPercents",{10}}}, Json{{"producerEnergy",true}}})) {
        auto forged = state; forged.update(patch);
        bool denied = false; try { gangyi::checkedEcologyObservation(config, forged, 1); } catch (...) { denied = true; }
        assert(denied);
    }
    state["producerEnergy"] = 0;
    assert(gangyi::checkedEcologyObservation(config, state, 1).at("energies") == Json::array({0.0,0.0,0.0}));
    std::cout << "生态能量模型、收支边界与伪造状态拒绝通过；不代表已注册组件或真实教学验收\n";
}
