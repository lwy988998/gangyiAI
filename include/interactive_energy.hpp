#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace gangyi {

inline double energyNumber(const nlohmann::json& value, double low, double high) {
    if (!value.is_number()) throw std::invalid_argument("能量模型参数须为数值");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high)
        throw std::invalid_argument("能量模型参数超出输入范围");
    return number;
}

inline nlohmann::json checkedEnergyConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "energy_lab")
        throw std::invalid_argument("能量模型类型无效");
    energyNumber(source.value("schemaVersion", Json(1)), 1, 1);
    return {{"type", "energy_lab"}, {"schemaVersion", 1},
        {"massKg", energyNumber(source.value("massKg", Json(2)), 0.01, 10000)},
        {"gravityMps2", energyNumber(source.value("gravityMps2", Json(9.8)), 0.1, 50)},
        {"initialHeightM", energyNumber(source.value("initialHeightM", Json(10)), -1000, 1000)},
        {"initialSpeedMps", energyNumber(source.value("initialSpeedMps", Json(0)), 0, 1000)},
        {"zeroHeightM", energyNumber(source.value("zeroHeightM", Json(0)), -1000, 1000)},
        {"heightM", energyNumber(source.value("heightM", Json(0)), -1000, 1000)},
        {"nonConservativeWorkJ", energyNumber(source.value("nonConservativeWorkJ", Json(0)), -1000000, 1000000)}};
}

inline nlohmann::json checkedEnergyObservation(const nlohmann::json& source,
                                              const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedEnergyConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 5 ||
        !state.contains("schemaVersion") || !state.contains("contentVersion") ||
        !state.contains("massKg") || !state.contains("heightM") || !state.contains("nonConservativeWorkJ"))
        throw std::invalid_argument("能量探索状态缺失或包含额外配置、结果、分数");
    energyNumber(state.at("schemaVersion"), 1, 1);
    energyNumber(state.at("contentVersion"), version, version);
    const double mass = energyNumber(state.at("massKg"), 0.01, 10000);
    const double height = energyNumber(state.at("heightM"), -1000, 1000);
    const double work = energyNumber(state.at("nonConservativeWorkJ"), -1000000, 1000000);
    const double gravity = config.at("gravityMps2");
    const double initialHeight = config.at("initialHeightM"), zeroHeight = config.at("zeroHeightM");
    const double initialSpeed = config.at("initialSpeedMps");
    const double initialKinetic = 0.5 * mass * initialSpeed * initialSpeed;
    const double initialPotential = mass * gravity * (initialHeight - zeroHeight);
    const double potential = mass * gravity * (height - zeroHeight);
    // 直接使用高度差计算动能预算，避免先相加再相减造成不必要的抵消。
    const double gravityWork = mass * gravity * (initialHeight - height);
    const double kineticBudget = initialKinetic + gravityWork + work;
    const double tolerance = 64 * std::numeric_limits<double>::epsilon() *
        std::max({1.0, std::abs(initialKinetic), std::abs(gravityWork), std::abs(work)});
    const bool feasible = kineticBudget >= -tolerance;
    const double kinetic = std::max(0.0, kineticBudget);
    Json result = state;
    result["gravityMps2"] = gravity; result["initialHeightM"] = initialHeight;
    result["initialSpeedMps"] = initialSpeed; result["zeroHeightM"] = zeroHeight;
    result["initialKineticJ"] = initialKinetic; result["initialPotentialJ"] = initialPotential;
    result["initialMechanicalJ"] = initialKinetic + initialPotential;
    result["availableMechanicalJ"] = initialKinetic + initialPotential + work;
    result["candidatePotentialJ"] = potential; result["gravityWorkJ"] = gravityWork;
    result["kineticBudgetJ"] = kineticBudget; result["energyFeasible"] = feasible;
    result["kineticJ"] = feasible ? Json(kinetic) : Json(nullptr);
    result["speedMps"] = feasible ? Json(std::sqrt(2 * kinetic / mass)) : Json(nullptr);
    result["mechanicalJ"] = feasible ? Json(kinetic + potential) : Json(nullptr);
    result["energyDeficitJ"] = feasible ? 0.0 : -kineticBudget;
    result["balanceResidualJ"] = feasible ? Json(kinetic - initialKinetic - gravityWork - work) : Json(nullptr);
    result["energyUnit"] = "J"; result["speedUnit"] = "m/s";
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    result["dataKind"] = "idealized_teaching_model";
    result["model"] = "constant_gravity_work_energy_budget";
    result["sourceUrl"] = "https://openstax.org/books/college-physics-ap-courses-2e/pages/7-4-conservative-forces-and-potential-energy";
    return result;
}

} // namespace gangyi
