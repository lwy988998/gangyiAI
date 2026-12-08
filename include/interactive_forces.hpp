#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace gangyi {

inline double forceNumber(const nlohmann::json& value, double low, double high) {
    if (!value.is_number()) throw std::invalid_argument("受力参数须为数值");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high)
        throw std::invalid_argument("受力参数超出输入范围");
    return number;
}

inline nlohmann::json checkedForceConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "force_lab")
        throw std::invalid_argument("受力实验类型无效");
    forceNumber(source.value("schemaVersion", Json(1)), 1, 1);
    Json result = {{"type", "force_lab"}, {"schemaVersion", 1},
        {"massKg", forceNumber(source.value("massKg", Json(2)), 0.1, 100)},
        {"appliedForceN", forceNumber(source.value("appliedForceN", Json(5)), -100, 100)},
        {"staticCoefficient", forceNumber(source.value("staticCoefficient", Json(0.4)), 0, 2)},
        {"kineticCoefficient", forceNumber(source.value("kineticCoefficient", Json(0.3)), 0, 2)},
        {"gravityMps2", forceNumber(source.value("gravityMps2", Json(9.8)), 0.1, 20)}};
    if (result.at("kineticCoefficient").get<double>() > result.at("staticCoefficient").get<double>())
        throw std::invalid_argument("本模型要求动摩擦系数不大于静摩擦系数");
    return result;
}

inline nlohmann::json checkedForceObservation(const nlohmann::json& source,
                                             const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedForceConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 6 ||
        !state.contains("schemaVersion") || !state.contains("contentVersion") ||
        !state.contains("massKg") || !state.contains("appliedForceN") ||
        !state.contains("staticCoefficient") || !state.contains("kineticCoefficient"))
        throw std::invalid_argument("受力状态缺失或包含额外配置、结果、分数");
    forceNumber(state.at("schemaVersion"), 1, 1);
    forceNumber(state.at("contentVersion"), version, version);
    const double mass = forceNumber(state.at("massKg"), 0.1, 100);
    const double applied = forceNumber(state.at("appliedForceN"), -100, 100);
    const double muStatic = forceNumber(state.at("staticCoefficient"), 0, 2);
    const double muKinetic = forceNumber(state.at("kineticCoefficient"), 0, 2);
    if (muKinetic > muStatic) throw std::invalid_argument("本模型要求动摩擦系数不大于静摩擦系数");
    const double gravity = config.at("gravityMps2");
    const double normal = mass * gravity, maximumStatic = muStatic * normal;
    // 仅吸收浮点乘法的舍入误差，避免界面输入7.84被误判为超过7.84。
    const double tolerance = 32 * std::numeric_limits<double>::epsilon() * std::max(std::abs(applied), maximumStatic);
    const double excess = std::abs(applied) - maximumStatic;
    // 每次比较都从静止开始；等于最大静摩擦力时仍取可静止的极限状态。
    const bool startsSliding = excess > tolerance;
    const double friction = startsSliding ? (applied > 0 ? -1 : 1) * muKinetic * normal : -applied;
    const double net = startsSliding ? applied + friction : 0;
    Json result = state;
    result["gravityMps2"] = gravity; result["normalForceN"] = normal;
    result["weightN"] = normal; result["maximumStaticFrictionN"] = maximumStatic;
    result["frictionForceN"] = friction == 0 ? 0.0 : friction;
    result["netForceN"] = net; result["accelerationMps2"] = net / mass;
    result["regime"] = startsSliding ? "starts_sliding" : "static";
    result["frictionKind"] = startsSliding ? "kinetic" : "static";
    result["atStaticLimit"] = !startsSliding && maximumStatic > 0 && std::abs(excess) <= tolerance;
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    result["dataKind"] = "idealized_teaching_model";
    result["model"] = "horizontal_coulomb_friction_from_rest";
    result["forceUnit"] = "N"; result["accelerationUnit"] = "m/s²";
    result["sourceUrl"] = "https://openstax.org/books/university-physics-volume-1/pages/6-2-friction";
    return result;
}

} // namespace gangyi
