#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>

namespace gangyi {

inline constexpr double kMapSphereRadiusKm = 6371.0;

inline double mapCoordinate(const nlohmann::json& value, double low, double high) {
    if (!value.is_number()) throw std::invalid_argument("经纬度须为数值");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high)
        throw std::invalid_argument("经纬度超出范围");
    return number;
}

inline std::string mapText(const nlohmann::json& value, std::size_t maxBytes, bool empty = false) {
    if (!value.is_string()) throw std::invalid_argument("地点文本须为字符串");
    const auto text = value.get<std::string>();
    if ((!empty && text.empty()) || text.size() > maxBytes || std::any_of(text.begin(), text.end(), [](unsigned char c) { return c < 32; }))
        throw std::invalid_argument("地点文本为空、过长或含控制字符");
    return text;
}

inline std::string mapPointId(const nlohmann::json& value) {
    const auto id = mapText(value, 48);
    if (!std::all_of(id.begin(), id.end(), [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-'; })) throw std::invalid_argument("地点标识只接受ASCII字母、数字、下划线和连字符");
    return id;
}

inline nlohmann::json mapPointById(const nlohmann::json& points, const std::string& id) {
    for (const auto& point : points) if (point.at("id") == id) return point;
    throw std::invalid_argument("所选地点不属于本课配置");
}

inline nlohmann::json checkedMapConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "map_lab") throw std::invalid_argument("地图组件类型无效");
    mapCoordinate(source.value("schemaVersion", Json(1)), 1, 1);
    const auto dataset = source.value("datasetId", std::string("illustrative_coordinates"));
    Json points = Json::array({{{"id", "a"}, {"label", "示例点A（自编坐标）"}, {"latitude", 0}, {"longitude", 0}, {"sourceUrl", nullptr}, {"timeLabel", ""}},
                              {{"id", "b"}, {"label", "示例点B（自编坐标）"}, {"latitude", 0}, {"longitude", 90}, {"sourceUrl", nullptr}, {"timeLabel", ""}}});
    if (dataset == "course_locations") {
        const auto supplied = source.value("points", Json());
        if (!supplied.is_array() || supplied.size() < 2 || supplied.size() > 12) throw std::invalid_argument("课程地点须为2至12项");
        points = Json::array(); std::set<std::string> ids;
        const std::set<std::string> fields = {"id", "label", "latitude", "longitude", "sourceUrl", "timeLabel"};
        for (const auto& point : supplied) {
            if (!point.is_object()) throw std::invalid_argument("课程地点须为对象");
            for (const auto& field : point.items()) if (!fields.count(field.key())) throw std::invalid_argument("地点含未支持的数据字段");
            const auto id = mapPointId(point.at("id"));
            if (!ids.insert(id).second) throw std::invalid_argument("地点标识不能重复");
            const auto url = mapText(point.at("sourceUrl"), 2048);
            if (url.size() < 9 || url.rfind("https://", 0) != 0 || url.find(' ') != std::string::npos)
                throw std::invalid_argument("地点来源须为HTTPS链接");
            points.push_back({{"id", id}, {"label", mapText(point.at("label"), 120)},
                {"latitude", mapCoordinate(point.at("latitude"), -90, 90)}, {"longitude", mapCoordinate(point.at("longitude"), -180, 180)},
                {"sourceUrl", url}, {"timeLabel", mapText(point.value("timeLabel", Json("")), 120, true)}});
        }
    } else if (dataset != "illustrative_coordinates" || (source.contains("points") && source.at("points") != points)) {
        throw std::invalid_argument("未知地点集或试图把课程地点冒充自编示例");
    }
    const auto selected = mapPointId(source.value("selectedId", points.at(0).at("id")));
    const auto comparison = mapPointId(source.value("comparisonId", points.at(1).at("id")));
    mapPointById(points, selected); mapPointById(points, comparison);
    return {{"type", "map_lab"}, {"schemaVersion", 1}, {"datasetId", dataset}, {"points", points},
        {"selectedId", selected}, {"comparisonId", comparison},
        {"probeLatitude", mapCoordinate(source.value("probeLatitude", Json(0)), -90, 90)},
        {"probeLongitude", mapCoordinate(source.value("probeLongitude", Json(0)), -180, 180)}};
}

inline double mapCentralAngle(double latitudeA, double longitudeA, double latitudeB, double longitudeB) {
    const double rad = std::acos(-1.0) / 180;
    const double a = latitudeA * rad, b = longitudeA * rad, c = latitudeB * rad, d = longitudeB * rad;
    const double ux = std::cos(a) * std::cos(b), uy = std::cos(a) * std::sin(b), uz = std::sin(a);
    const double vx = std::cos(c) * std::cos(d), vy = std::cos(c) * std::sin(d), vz = std::sin(c);
    // atan2(叉积模,点积)在重合、反经线和对跖点附近仍有限，不对舍入越界数取acos。
    return std::atan2(std::hypot(uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx), ux * vx + uy * vy + uz * vz);
}

inline nlohmann::json checkedMapObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedMapConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 6 || !state.contains("schemaVersion") || !state.contains("contentVersion") ||
        !state.contains("selectedId") || !state.contains("comparisonId") || !state.contains("probeLatitude") || !state.contains("probeLongitude"))
        throw std::invalid_argument("地图状态缺失或含固定地点、结果、分数");
    mapCoordinate(state.at("schemaVersion"), 1, 1); mapCoordinate(state.at("contentVersion"), version, version);
    const auto selectedId = mapPointId(state.at("selectedId")), comparisonId = mapPointId(state.at("comparisonId"));
    const auto selected = mapPointById(config.at("points"), selectedId), comparison = mapPointById(config.at("points"), comparisonId);
    const double latitude = mapCoordinate(state.at("probeLatitude"), -90, 90), longitude = mapCoordinate(state.at("probeLongitude"), -180, 180);
    const double latA = selected.at("latitude"), lonA = selected.at("longitude"), latB = comparison.at("latitude"), lonB = comparison.at("longitude");
    const double angle = mapCentralAngle(latA, lonA, latB, lonB);
    Json result = state;
    result["datasetId"] = config.at("datasetId"); result["selectedPoint"] = selected; result["comparisonPoint"] = comparison;
    result["latitudeDifferenceDeg"] = latB - latA; result["longitudeSeparationDeg"] = std::abs(std::fmod(lonB - lonA + 540, 360) - 180);
    result["comparisonCentralAngleDeg"] = angle * 180 / std::acos(-1.0);
    result["comparisonDistanceKm"] = angle * kMapSphereRadiusKm;
    result["probeToSelectedKm"] = mapCentralAngle(latitude, longitude, latA, lonA) * kMapSphereRadiusKm;
    result["containsPole"] = std::abs(latA) == 90 || std::abs(latB) == 90;
    result["sphereRadiusKm"] = kMapSphereRadiusKm; result["distanceUnit"] = "km";
    result["radiusSourceUrl"] = "https://nssdc.gsfc.nasa.gov/planetary/factsheet/earthfact.html";
    result["dataKind"] = config.at("datasetId") == "course_locations" ? "course_provided_not_verified" : "illustrative_not_observed";
    result["distanceModel"] = "spherical_short_great_circle_arc"; result["projection"] = "equirectangular_illustration";
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    return result;
}

} // namespace gangyi
