#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace gangyi {

// OpenMAIC 深度交互扩展：思维导图、互动小游戏、浏览器内 JS 编程、轻量三维几何/分子可视化。
inline bool isOpenmaicLab(const std::string& type) {
    return type == "mindmap_lab" || type == "quiz_game_lab" || type == "code_lab" || type == "scene3d_lab";
}

inline std::string openmaicText(const nlohmann::json& obj, const std::string& key, std::size_t maxBytes) {
    if (!obj.is_object() || !obj.contains(key) || !obj.at(key).is_string())
        throw std::invalid_argument("扩展互动缺少必要文本：" + key);
    const auto& value = obj.at(key).get_ref<const std::string&>();
    if (value.empty() || value.size() > maxBytes)
        throw std::invalid_argument("扩展互动文本长度无效：" + key);
    return value;
}

inline std::string openmaicOptText(const nlohmann::json& obj, const std::string& key, std::size_t maxBytes, const std::string& fallback = {}) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) return fallback;
    if (!obj.at(key).is_string()) throw std::invalid_argument("扩展互动可选文本格式无效：" + key);
    const auto& value = obj.at(key).get_ref<const std::string&>();
    if (value.size() > maxBytes) throw std::invalid_argument("扩展互动文本过长：" + key);
    return value.empty() ? fallback : value;
}

inline double openmaicNum(const nlohmann::json& obj, const std::string& key, double fallback, double lo, double hi) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) return fallback;
    if (!obj.at(key).is_number()) throw std::invalid_argument("扩展互动参数须为数值：" + key);
    const double v = obj.at(key).get<double>();
    if (!std::isfinite(v) || v < lo || v > hi)
        throw std::invalid_argument("扩展互动数值超出范围：" + key);
    return v;
}

inline nlohmann::json checkedMindmapNode(const nlohmann::json& node, int depth, std::set<std::string>& seenIds) {
    using Json = nlohmann::json;
    if (depth > 4) throw std::invalid_argument("思维导图深度不能超过 4 层");
    if (!node.is_object()) throw std::invalid_argument("思维导图节点必须为对象");
    const auto id = openmaicText(node, "id", 80);
    if (!seenIds.insert(id).second) throw std::invalid_argument("思维导图节点标识重复：" + id);
    if (seenIds.size() > 40) throw std::invalid_argument("思维导图最多包含 40 个节点");
    Json out = {{"id", id}, {"label", openmaicText(node, "label", 160)}};
    const auto note = openmaicOptText(node, "note", 600);
    if (!note.empty()) out["note"] = note;
    Json children = Json::array();
    if (node.contains("children")) {
        if (!node.at("children").is_array()) throw std::invalid_argument("思维导图子节点须为数组");
        for (const auto& child : node.at("children"))
            children.push_back(checkedMindmapNode(child, depth + 1, seenIds));
    }
    out["children"] = std::move(children);
    return out;
}

inline nlohmann::json checkedMindmapConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    Json rootInput = source.contains("root") ? source.at("root") : Json{
        {"id", "root"},
        {"label", openmaicOptText(source, "topic", 160, "核心概念梳理")},
        {"note", "点击节点查看说明，可折叠分支或配合老师讲解聚焦。"},
        {"children", {
            {{"id", "branch-1"}, {"label", "核心定义"}, {"note", "明确基本概念与适用条件"}},
            {{"id", "branch-2"}, {"label", "常见误区"}, {"note", "区分易混淆概念"}}
        }}
    };
    std::set<std::string> seenIds;
    auto root = checkedMindmapNode(rootInput, 1, seenIds);
    const auto focusNodeId = openmaicOptText(source, "focusNodeId", 80, root.at("id").get<std::string>());
    if (!seenIds.count(focusNodeId))
        throw std::invalid_argument("mindmap_lab focusNodeId 不存在于节点树中");
    return {
        {"type", "mindmap_lab"},
        {"schemaVersion", 1},
        {"topic", openmaicOptText(source, "topic", 200, root.at("label").get<std::string>())},
        {"root", std::move(root)},
        {"focusNodeId", focusNodeId}
    };
}

inline nlohmann::json checkedQuizGameConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    const auto mode = openmaicOptText(source, "mode", 24, "match");
    if (mode != "match" && mode != "order" && mode != "classify")
        throw std::invalid_argument("quiz_game_lab 只支持 match、order 或 classify 模式");
    const auto prompt = openmaicOptText(source, "prompt", 400, "动手完成配对/排序/分类挑战");
    Json rawCategories = source.value("categories", Json::array());
    std::set<std::string> catSet;
    if (mode == "classify") {
        if (rawCategories.empty()) rawCategories = Json::array({"类别 A", "类别 B"});
        if (!rawCategories.is_array() || rawCategories.size() < 2 || rawCategories.size() > 6)
            throw std::invalid_argument("classify 模式需要 2 至 6 个分类名称");
        for (const auto& c : rawCategories) {
            if (!c.is_string() || c.get<std::string>().empty() || c.get<std::string>().size() > 120)
                throw std::invalid_argument("分类名称无效");
            if (!catSet.insert(c.get<std::string>()).second) throw std::invalid_argument("分类名称不能重复");
        }
    }
    Json rawItems = source.value("items", Json::array());
    if (rawItems.empty()) {
        rawItems = mode == "classify"
            ? Json::array({{{"id", "i1"}, {"label", "示例条目 1"}, {"category", rawCategories.at(0)}},
                           {{"id", "i2"}, {"label", "示例条目 2"}, {"category", rawCategories.at(1)}}})
            : mode == "order"
            ? Json::array({{{"id", "i1"}, {"label", "第一步"}, {"rank", 1}},
                           {{"id", "i2"}, {"label", "第二步"}, {"rank", 2}}})
            : Json::array({{{"id", "i1"}, {"label", "概念 A"}, {"target", "含义 A"}},
                           {{"id", "i2"}, {"label", "概念 B"}, {"target", "含义 B"}}});
    }
    if (!rawItems.is_array() || rawItems.size() < 2 || rawItems.size() > 16)
        throw std::invalid_argument("quiz_game_lab 条目数量需在 2 至 16 项之间");
    Json items = Json::array();
    std::set<std::string> ids;
    for (const auto& item : rawItems) {
        if (!item.is_object()) throw std::invalid_argument("小游戏条目必须为对象");
        const auto id = openmaicText(item, "id", 80);
        if (!ids.insert(id).second) throw std::invalid_argument("小游戏条目标识重复：" + id);
        Json clean = {{"id", id}, {"label", openmaicText(item, "label", 240)}};
        if (mode == "match") {
            clean["target"] = openmaicText(item, "target", 240);
        } else if (mode == "order") {
            const int rank = item.value("rank", static_cast<int>(items.size()) + 1);
            if (rank < 1 || rank > 16) throw std::invalid_argument("排序序号须在 1 至 16 之间");
            clean["rank"] = rank;
        } else {
            const auto cat = openmaicText(item, "category", 120);
            if (!catSet.count(cat)) throw std::invalid_argument("条目的分类不存在于 categories 中");
            clean["category"] = cat;
        }
        items.push_back(std::move(clean));
    }
    Json out = {{"type", "quiz_game_lab"}, {"schemaVersion", 1}, {"mode", mode}, {"prompt", prompt}, {"items", std::move(items)}};
    if (mode == "classify") out["categories"] = rawCategories;
    return out;
}

inline nlohmann::json checkedCodeConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    const auto language = openmaicOptText(source, "language", 24, "javascript");
    if (language != "javascript")
        throw std::invalid_argument("code_lab 当前仅支持浏览器沙箱 JavaScript");
    const auto starterCode = openmaicOptText(source, "starterCode", 4000,
        "// 编写一个函数并调用查看输出\nfunction solve(x) {\n  return x * 2;\n}\nsolve(5);");
    const auto hint = openmaicOptText(source, "hint", 600);
    Json rawTests = source.value("tests", Json::array());
    if (!rawTests.is_array() || rawTests.size() > 8)
        throw std::invalid_argument("code_lab 最多包含 8 条自测用例");
    Json tests = Json::array();
    for (const auto& t : rawTests) {
        if (!t.is_object()) throw std::invalid_argument("测试用例必须为对象");
        tests.push_back({
            {"name", openmaicText(t, "name", 160)},
            {"expr", openmaicText(t, "expr", 400)},
            {"expected", openmaicText(t, "expected", 400)}
        });
    }
    Json out = {{"type", "code_lab"}, {"schemaVersion", 1}, {"language", language}, {"starterCode", starterCode}, {"tests", std::move(tests)}};
    if (!hint.empty()) out["hint"] = hint;
    return out;
}

inline nlohmann::json checkedScene3dConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    const auto preset = openmaicOptText(source, "preset", 32, "cube");
    if (preset != "cube" && preset != "pyramid" && preset != "prism" && preset != "tetrahedron" &&
        preset != "water_mol" && preset != "methane_mol" && preset != "custom")
        throw std::invalid_argument("scene3d_lab 预设不支持：" + preset);
    Json out = {
        {"type", "scene3d_lab"},
        {"schemaVersion", 1},
        {"preset", preset},
        {"yaw", openmaicNum(source, "yaw", 28.0, -180.0, 180.0)},
        {"pitch", openmaicNum(source, "pitch", 22.0, -89.0, 89.0)},
        {"zoom", openmaicNum(source, "zoom", 1.0, 0.4, 3.0)},
        {"showAxes", source.value("showAxes", true)}
    };
    const auto highlightIds = source.value("highlightIds", Json::array());
    if (!highlightIds.is_array() || highlightIds.size() > 16)
        throw std::invalid_argument("scene3d_lab highlightIds 最多 16 项");
    for (const auto& h : highlightIds) {
        if (!h.is_string() || h.get<std::string>().size() > 40) throw std::invalid_argument("三维高亮点标识无效");
    }
    out["highlightIds"] = highlightIds;
    std::set<std::string> vIds;
    if (source.contains("vertices")) {
        const auto& verts = source.at("vertices");
        if (!verts.is_array() || verts.size() > 32) throw std::invalid_argument("scene3d_lab 顶点最多 32 个");
        Json cleanVerts = Json::array();
        for (const auto& v : verts) {
            if (!v.is_object()) throw std::invalid_argument("顶点必须为对象");
            const auto id = openmaicText(v, "id", 40);
            if (!vIds.insert(id).second) throw std::invalid_argument("顶点标识重复：" + id);
            Json cv = {{"id", id}, {"x", openmaicNum(v, "x", 0.0, -20.0, 20.0)},
                       {"y", openmaicNum(v, "y", 0.0, -20.0, 20.0)}, {"z", openmaicNum(v, "z", 0.0, -20.0, 20.0)}};
            const auto label = openmaicOptText(v, "label", 60);
            const auto color = openmaicOptText(v, "color", 32);
            if (!label.empty()) cv["label"] = label;
            if (!color.empty()) cv["color"] = color;
            cleanVerts.push_back(std::move(cv));
        }
        out["vertices"] = std::move(cleanVerts);
    } else if (preset == "custom") {
        throw std::invalid_argument("custom 模式必须提供 vertices 数组");
    }
    if (source.contains("edges")) {
        const auto& edges = source.at("edges");
        if (!edges.is_array() || edges.size() > 64) throw std::invalid_argument("scene3d_lab 边最多 64 条");
        Json cleanEdges = Json::array();
        for (const auto& e : edges) {
            if (!e.is_object()) throw std::invalid_argument("边必须为对象");
            const auto from = openmaicText(e, "from", 40), to = openmaicText(e, "to", 40);
            if (!vIds.empty() && (!vIds.count(from) || !vIds.count(to)))
                throw std::invalid_argument("边引用了不存在的顶点标识");
            Json ce = {{"from", from}, {"to", to}, {"dashed", e.value("dashed", false)}};
            const auto label = openmaicOptText(e, "label", 60);
            if (!label.empty()) ce["label"] = label;
            cleanEdges.push_back(std::move(ce));
        }
        out["edges"] = std::move(cleanEdges);
    }
    if (source.contains("vectors")) {
        const auto& vectors = source.at("vectors");
        if (!vectors.is_array() || vectors.size() > 8) throw std::invalid_argument("scene3d_lab 向量最多 8 条");
        Json cleanVecs = Json::array();
        for (const auto& vec : vectors) {
            if (!vec.is_object()) throw std::invalid_argument("三维向量必须为对象");
            Json cv = {{"from", openmaicText(vec, "from", 40)}, {"to", openmaicText(vec, "to", 40)}};
            const auto color = openmaicOptText(vec, "color", 32);
            const auto label = openmaicOptText(vec, "label", 60);
            if (!color.empty()) cv["color"] = color;
            if (!label.empty()) cv["label"] = label;
            cleanVecs.push_back(std::move(cv));
        }
        out["vectors"] = std::move(cleanVecs);
    }
    return out;
}

inline nlohmann::json checkedOpenmaicConfig(const nlohmann::json& source) {
    const auto type = source.value("type", "");
    if (type == "mindmap_lab") return checkedMindmapConfig(source);
    if (type == "quiz_game_lab") return checkedQuizGameConfig(source);
    if (type == "code_lab") return checkedCodeConfig(source);
    if (type == "scene3d_lab") return checkedScene3dConfig(source);
    throw std::invalid_argument("未知的扩展互动类型：" + type);
}

inline void collectMindmapIds(const nlohmann::json& node, std::set<std::string>& out) {
    if (!node.is_object()) return;
    if (node.contains("id") && node.at("id").is_string()) out.insert(node.at("id").get<std::string>());
    for (const auto& c : node.value("children", nlohmann::json::array())) collectMindmapIds(c, out);
}

inline nlohmann::json checkedOpenmaicObservation(const nlohmann::json& source,
                                                 const nlohmann::json& state, int contentVersion) {
    using Json = nlohmann::json;
    const auto config = checkedOpenmaicConfig(source);
    const auto type = config.at("type").get<std::string>();
    if (!state.is_object() || !state.value("schemaVersion", Json()).is_number_integer() || state.at("schemaVersion") != 1 ||
        !state.value("contentVersion", Json()).is_number_integer() || state.at("contentVersion") != contentVersion)
        throw std::invalid_argument("互动状态版本已变化，请重新探索当前内容");
    for (const auto* forbidden : {"score", "scoringEligible", "grade", "mastered"}) {
        if (state.contains(forbidden)) throw std::invalid_argument("探索活动不能自报成绩字段");
    }
    Json result = state;
    result["kind"] = "exploration";
    result["scoringEligible"] = false;
    result["inputSource"] = "browser_report";
    result["resultSource"] = "interactive_exploration";
    if (type == "mindmap_lab") {
        std::set<std::string> ids;
        collectMindmapIds(config.at("root"), ids);
        const auto selectedId = openmaicOptText(state, "selectedNodeId", 80, config.at("focusNodeId").get<std::string>());
        if (!ids.count(selectedId)) throw std::invalid_argument("所选思维导图节点不存在");
        const auto collapsed = state.value("collapsedIds", Json::array());
        if (!collapsed.is_array() || collapsed.size() > 40) throw std::invalid_argument("折叠节点列表无效");
        for (const auto& cid : collapsed) {
            if (!cid.is_string() || !ids.count(cid.get<std::string>()))
                throw std::invalid_argument("折叠节点标识无效");
        }
        result["selectedNodeId"] = selectedId;
        result["nodeCount"] = ids.size();
        result["collapsedCount"] = collapsed.size();
    } else if (type == "quiz_game_lab") {
        const auto answers = state.value("answers", Json::object());
        if (!answers.is_object() || answers.size() > 16) throw std::invalid_argument("小游戏作答对象无效");
        int correct = 0;
        const auto mode = config.at("mode").get<std::string>();
        const auto& items = config.at("items");
        for (const auto& item : items) {
            const auto id = item.at("id").get<std::string>();
            if (!answers.contains(id)) continue;
            if (mode == "match" && answers.at(id) == item.at("target")) ++correct;
            else if (mode == "order" && answers.at(id) == item.at("rank")) ++correct;
            else if (mode == "classify" && answers.at(id) == item.at("category")) ++correct;
        }
        result["correctCount"] = correct;
        result["totalCount"] = items.size();
        result["allMatched"] = (correct == static_cast<int>(items.size()));
    } else if (type == "code_lab") {
        const auto code = openmaicOptText(state, "code", 8000);
        const int totalTests = static_cast<int>(config.at("tests").size());
        const int passed = state.value("passedCount", 0);
        if (!state.value("passedCount", Json(0)).is_number_integer() || passed < 0 || passed > totalTests)
            throw std::invalid_argument("代码自测通过计数无效");
        result["codeLength"] = code.size();
        result["passedCount"] = passed;
        result["totalTests"] = totalTests;
    } else {
        result["preset"] = openmaicOptText(state, "preset", 32, config.at("preset").get<std::string>());
        result["yaw"] = openmaicNum(state, "yaw", config.at("yaw"), -180.0, 180.0);
        result["pitch"] = openmaicNum(state, "pitch", config.at("pitch"), -89.0, 89.0);
        result["zoom"] = openmaicNum(state, "zoom", config.at("zoom"), 0.4, 3.0);
        result["showAxes"] = state.value("showAxes", config.value("showAxes", true));
        const auto hl = state.value("highlightIds", config.at("highlightIds"));
        if (!hl.is_array() || hl.size() > 16) throw std::invalid_argument("三维高亮点数组无效");
        result["highlightIds"] = hl;
    }
    return result;
}

}  // namespace gangyi
