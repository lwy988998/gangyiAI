#ifdef NDEBUG
#undef NDEBUG
#endif
#include "interactive_capabilities.hpp"
#include <cassert>
#include <iostream>

int main() {
    using Json = nlohmann::json;
    const Json config = {{"type", "force_lab"}, {"gravityMps2", 10}};
    Json state = {{"schemaVersion", 1}, {"contentVersion", 3}, {"massKg", 2},
                  {"appliedForceN", 5}, {"staticCoefficient", 0.4}, {"kineticCoefficient", 0.3}};
    const auto observe = [&](const Json& current) { return gangyi::checkedLabObservation(config, current, 3); };
    auto value = observe(state);
    assert(value.at("regime") == "static" && value.at("frictionForceN") == -5);
    assert(value.at("netForceN") == 0 && value.at("accelerationMps2") == 0);
    state["appliedForceN"] = 8; value = observe(state);
    assert(value.at("atStaticLimit") == true && value.at("regime") == "static");
    state["appliedForceN"] = 10; value = observe(state);
    assert(value.at("regime") == "starts_sliding" && value.at("frictionKind") == "kinetic");
    assert(value.at("frictionForceN") == -6 && value.at("netForceN") == 4 && value.at("accelerationMps2") == 2);
    assert(value.at("normalForceN") == 20 && value.at("weightN") == 20);
    assert(value.at("resultSource") == "program_calculation" && value.at("scoringEligible") == false);
    for (double force : {-100.0, -8.01, -8.0, -1.0, 0.0, 1.0, 8.0, 8.01, 100.0}) {
        state["appliedForceN"] = force; value = observe(state);
        auto reversed = state; reversed["appliedForceN"] = -force; const auto mirror = observe(reversed);
        assert(value.at("regime") == mirror.at("regime"));
        assert(value.at("frictionForceN").get<double>() == -mirror.at("frictionForceN").get<double>());
        const double net = value.at("netForceN");
        assert(std::abs(net - force - value.at("frictionForceN").get<double>()) < 1e-12);
        assert(std::abs(value.at("accelerationMps2").get<double>() * 2 - net) < 1e-12);
    }
    state["staticCoefficient"] = 0; state["kineticCoefficient"] = 0; state["appliedForceN"] = 4;
    value = observe(state); assert(value.at("accelerationMps2") == 2 && value.at("frictionForceN") == 0);
    state["massKg"] = 4; assert(observe(state).at("accelerationMps2") == 1);
    state["appliedForceN"] = 0; value = observe(state);
    assert(value.at("regime") == "static" && value.at("atStaticLimit") == false);
    for (const auto& patch : Json::array({Json{{"contentVersion", 2}},Json{{"schemaVersion", true}},Json{{"score", 100}},
        Json{{"netForceN", 999}},Json{{"gravityMps2", 10}},Json{{"massKg", true}},Json{{"massKg", 0}},
        Json{{"appliedForceN", 101}},Json{{"staticCoefficient", -1}},Json{{"kineticCoefficient", 0.5}}})) {
        auto bad = state; bad.update(patch); bool denied = false;
        try { observe(bad); } catch (const std::exception&) { denied = true; }
        assert(denied);
    }
    for (const auto& patch : Json::array({Json{{"gravityMps2", 0}},Json{{"kineticCoefficient", 0.5}},Json{{"staticCoefficient", "0.4"}}})) {
        auto bad = config; bad.update(patch); bool denied = false;
        try { gangyi::checkedLabConfig(bad); } catch (const std::exception&) { denied = true; }
        assert(denied);
    }
    bool registered = false;
    const auto capabilities = gangyi::interactiveCapabilities();
    for (const auto& item : capabilities.at("components")) if (item.at("type") == "force_lab") {
        registered = true; assert(item.at("scoringEligible") == false);
        assert(item.at("example") == gangyi::checkedForceConfig({{"type", "force_lab"}}));
    }
    assert(registered);
    state = {{"schemaVersion",1},{"contentVersion",3},{"massKg",2},{"appliedForceN",7.84},
             {"staticCoefficient",0.4},{"kineticCoefficient",0.3}};
    const Json decimalConfig = {{"type","force_lab"},{"gravityMps2",9.8}};
    assert(gangyi::checkedLabObservation(decimalConfig,state,3).at("atStaticLimit") == true);
    state["appliedForceN"] = 7.840001;
    assert(gangyi::checkedLabObservation(decimalConfig,state,3).at("regime") == "starts_sliding");
    std::cout << "受力模型的阈值、方向对称、牛顿第二定律、能力目录与伪造拒绝通过\n";
}
