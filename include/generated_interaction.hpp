#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace gangyi {
namespace generated {
using Json = nlohmann::json;

// AI编写有限指令程序，解释器没有脚本、网络、文件或宿主调用入口。
inline void require(bool valid, const std::string& message) {
    if (!valid) throw std::invalid_argument("生成互动：" + message);
}
inline double number(const Json& value, double low = -1e9, double high = 1e9) {
    require(value.is_number(), "需要有限数值");
    const double result = value.get<double>();
    require(std::isfinite(result) && result >= low && result <= high, "数值越界");
    return result;
}
inline std::string label(const Json& value, std::size_t maximum = 400) {
    require(value.is_string(), "需要文字");
    const auto result = value.get<std::string>();
    require(!result.empty() && result.size() <= maximum, "文字为空或过长");
    return result;
}
inline void validateStudentText(const Json& value) {
    require(value.is_string(), "学生回答须为文字");
    const auto& text = value.get_ref<const std::string&>();
    require(text.size() <= 480, "每项回答最多480个UTF8字节");
    for (const unsigned char character : text)
        require(character == '\t' || character == '\n' || (character >= 32 && character != 127), "回答含无效控制字符");
}
inline std::string identifier(const Json& value) {
    const auto id = label(value, 32);
    require(id != "__proto__" && id != "constructor" && id != "prototype", "变量名称无效");
    for (std::size_t i = 0; i < id.size(); ++i) {
        const char c = id[i];
        require((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
            (i > 0 && c >= '0' && c <= '9'), "变量名称只允许英文标识符");
    }
    return id;
}
inline void fields(const Json& item, const std::set<std::string>& allowed) {
    require(item.is_object(), "需要对象");
    for (const auto& entry : item.items()) require(allowed.count(entry.key()), "不支持字段 " + entry.key());
}
inline void array(const Json& value, std::size_t maximum, std::size_t minimum = 0) {
    require(value.is_array() && value.size() >= minimum && value.size() <= maximum, "列表长度越界");
}
inline double inputValue(const Json& item, const Json& value) {
    const double result = number(value, item.at("min").get<double>(), item.at("max").get<double>());
    if (item.at("control") == "select" || item.at("control") == "toggle")
        require(std::floor(result) == result, "选项或开关需要有效的整数状态");
    return result;
}
inline int arity(const std::string& op) {
    if (op == "sin" || op == "cos" || op == "tan" || op == "sqrt" || op == "abs" || op == "neg") return 1;
    if (op == "if" || op == "clamp") return 3;
    if (op == "+" || op == "-" || op == "*" || op == "/" || op == "pow" || op == "min" || op == "max" ||
        op == "lt" || op == "le" || op == "eq") return 2;
    require(false, "未知运算 " + op); return 0;
}
inline void expression(const Json& expr, const std::set<std::string>& names, int& budget, int depth = 0) {
    require(--budget >= 0 && depth <= 16, "表达式超过指令或深度限制");
    if (expr.is_number()) { number(expr); return; }
    if (expr.is_string()) { require(names.count(expr.get<std::string>()), "变量不存在或被前向引用"); return; }
    require(expr.is_array() && !expr.empty() && expr[0].is_string(), "表达式须为数值、变量名或运算数组");
    require(expr.size() == static_cast<std::size_t>(arity(expr[0].get<std::string>()) + 1), "运算参数数量不符");
    for (std::size_t i = 1; i < expr.size(); ++i) expression(expr[i], names, budget, depth + 1);
}
inline double evaluate(const Json& expr, const std::map<std::string, double>& values, int& budget) {
    require(--budget >= 0, "运行指令预算耗尽");
    if (expr.is_number()) return number(expr);
    if (expr.is_string()) return values.at(expr.get<std::string>());
    const auto op = expr[0].get<std::string>();
    const double a = evaluate(expr[1], values, budget);
    // 条件只执行选中的分支，允许显式保护除零、开方等定义域。
    if (op == "if") return evaluate(expr[a != 0 ? 2 : 3], values, budget);
    double result = 0;
    if (op == "sin") result = std::sin(a);
    else if (op == "cos") result = std::cos(a);
    else if (op == "tan") result = std::tan(a);
    else if (op == "sqrt") result = std::sqrt(a);
    else if (op == "abs") result = std::abs(a);
    else if (op == "neg") result = -a;
    else {
        const double b = evaluate(expr[2], values, budget);
        if (op == "+") result = a + b;
        else if (op == "-") result = a - b;
        else if (op == "*") result = a * b;
        else if (op == "/") { require(b != 0, "计算遇到除零，请修改参数或生成规则"); result = a / b; }
        else if (op == "pow") result = std::pow(a, b);
        else if (op == "min") result = std::min(a, b);
        else if (op == "max") result = std::max(a, b);
        else if (op == "lt") result = a < b;
        else if (op == "le") result = a <= b;
        else if (op == "eq") result = a == b;
        else if (op == "clamp") { const double c = evaluate(expr[3], values, budget); require(b <= c, "clamp范围颠倒"); result = std::max(b, std::min(c, a)); }
    }
    return number(result);
}
} // namespace generated

inline nlohmann::json checkedGeneratedConfig(const nlohmann::json& source) {
    using namespace generated;
    require(source.is_object() && source.value("type", "") == "generated_lab" && source.dump().size() <= 48000, "类型无效或程序超过48000字节");
    fields(source, {"type", "schemaVersion", "objective", "assumptions", "variables", "derived", "scene", "readouts", "actions", "textInputs", "id", "title", "caption", "status"});
    require(source.value("schemaVersion", Json(1)).is_number_integer() && source.value("schemaVersion", Json(1)) == 1, "协议版本不支持");
    Json result = {{"type", "generated_lab"}, {"schemaVersion", 1},
        {"objective", label(source.at("objective"))}, {"assumptions", label(source.at("assumptions"), 1200)}};
    const auto& variables = source.at("variables"); array(variables, 16, source.contains("textInputs") ? 0 : 1);
    const auto& derived = source.at("derived"); array(derived, 32);
    const auto& scene = source.at("scene"); array(scene, 64);
    const auto& readouts = source.at("readouts"); array(readouts, 16);
    const auto& actions = source.at("actions"); array(actions, 8);
    std::set<std::string> names, writable, draggable;
    int budget = 4096;
    for (const auto& item : variables) {
        fields(item, {"id", "label", "min", "max", "step", "initial", "control", "options"});
        const auto id = identifier(item.at("id")); require(names.insert(id).second, "变量重复"); writable.insert(id);
        label(item.at("label"), 160);
        const double low = number(item.at("min"), -1e6, 1e6), high = number(item.at("max"), -1e6, 1e6);
        require(low < high, "变量上下界无效");
        number(item.at("step"), 1e-6, high - low);
        const auto control = item.at("control");
        require(control == "range" || control == "number" || control == "hidden" || control == "select" || control == "toggle", "控件类型无效");
        if (control == "select") {
            const auto& options = item.at("options"); array(options, 16, 2);
            std::set<std::string> labels;
            for (const auto& option : options) require(labels.insert(label(option, 160)).second, "选项文字重复");
            require(low == 0 && high == static_cast<double>(options.size() - 1) && item.at("step") == 1, "选项范围须为0至选项数减1，步长为1");
        } else {
            require(!item.contains("options"), "只有选择控件允许选项");
            if (control == "toggle") require(low == 0 && high == 1 && item.at("step") == 1, "开关范围须为0至1，步长为1");
            else draggable.insert(id);
        }
        inputValue(item, item.at("initial"));
    }
    for (const auto& item : derived) {
        fields(item, {"id", "expr"}); const auto id = identifier(item.at("id"));
        require(!names.count(id), "派生变量重复"); expression(item.at("expr"), names, budget); names.insert(id);
    }
    if (source.contains("textInputs")) {
        const auto& inputs = source.at("textInputs"); array(inputs, 3, 1);
        auto ids = names;
        for (const auto& input : inputs) {
            fields(input, {"id", "label"});
            require(ids.insert(identifier(input.at("id"))).second, "文字问题标识与其他输入重复");
            label(input.at("label"), 160);
        }
        result["textInputs"] = inputs;
    }
    for (const auto& item : readouts) {
        fields(item, {"label", "expr", "unit"}); label(item.at("label"), 160);
        if (item.contains("unit")) label(item.at("unit"), 40);
        expression(item.at("expr"), names, budget);
    }
    for (const auto& item : actions) {
        fields(item, {"label", "set"}); label(item.at("label"), 160); const auto& changes = item.at("set");
        require(changes.is_object() && !changes.empty() && changes.size() <= 16, "按钮赋值无效");
        for (const auto& change : changes.items()) { require(writable.count(change.key()), "按钮只能更新输入变量"); expression(change.value(), names, budget); }
    }
    for (const auto& item : scene) {
        const auto kind = item.value("kind", "");
        require(kind == "line" || kind == "circle" || kind == "rect" || kind == "polygon" || kind == "polyline" || kind == "text", "未知绘图指令");
        std::set<std::string> allowed = {"kind", "tone", "when"};
        if (kind == "polygon" || kind == "polyline") allowed.insert("points");
        else { allowed.insert("x"); allowed.insert("y"); }
        if (kind == "line") { allowed.insert("x2"); allowed.insert("y2"); }
        if (kind == "circle") { allowed.insert("r"); allowed.insert("drag"); }
        if (kind == "rect") { allowed.insert("width"); allowed.insert("height"); allowed.insert("drag"); }
        if (kind == "text") allowed.insert("text");
        fields(item, allowed);
        if (item.contains("when")) expression(item.at("when"), names, budget);
        require(item.value("tone", "primary") == "primary" || item.value("tone", "primary") == "muted" || item.value("tone", "primary") == "accent", "未知绘图色");
        if (kind == "polygon" || kind == "polyline") {
            const auto& points = item.at("points"); array(points, 64, kind == "polygon" ? 3 : 2);
            for (const auto& point : points) { array(point, 2, 2); expression(point[0], names, budget); expression(point[1], names, budget); }
        } else {
            expression(item.at("x"), names, budget); expression(item.at("y"), names, budget);
            if (kind == "line") { expression(item.at("x2"), names, budget); expression(item.at("y2"), names, budget); }
            if (kind == "circle") expression(item.at("r"), names, budget);
            if (kind == "rect") { expression(item.at("width"), names, budget); expression(item.at("height"), names, budget); }
            if (kind == "text") label(item.at("text"), 160);
        }
        if (item.contains("drag")) {
            const auto& drag = item.at("drag"); fields(drag, {"x", "y"});
            require(kind == "circle" || kind == "rect", "只允许拖动点或矩形");
            require(!drag.empty(), "拖动须绑定变量");
            for (const auto& binding : drag.items()) {
                const auto id = identifier(binding.value()); require(draggable.count(id), "拖动只能写入连续数值输入变量");
                require(item.at(binding.key()) == id, "拖动坐标须直接绑定同一变量");
            }
        }
    }
    for (const auto* key : {"variables", "derived", "scene", "readouts", "actions"}) result[key] = source.at(key);
    return result;
}

inline nlohmann::json checkedGeneratedObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using namespace generated;
    const auto config = checkedGeneratedConfig(source);
    const bool hasTextInputs = config.contains("textInputs");
    const std::set<std::string> stateFields = hasTextInputs
        ? std::set<std::string>{"schemaVersion", "contentVersion", "values", "textValues"}
        : std::set<std::string>{"schemaVersion", "contentVersion", "values"};
    fields(state, stateFields);
    require(state.value("schemaVersion", Json()).is_number_integer() && state.at("schemaVersion") == 1 &&
        state.value("contentVersion", Json()).is_number_integer() && state.at("contentVersion") == version, "状态版本已变化，请重新打开当前互动");
    const auto& values = state.at("values"); require(values.is_object() && values.size() == config.at("variables").size(), "输入变量数量不符");
    std::map<std::string, double> env;
    for (const auto& item : config.at("variables")) {
        const auto id = item.at("id").get<std::string>();
        env[id] = inputValue(item, values.at(id));
    }
    Json result = {{"type", "generated_lab"}, {"schemaVersion", 1}, {"contentVersion", version},
        {"values", values}, {"objective", config.at("objective")}, {"assumptions", config.at("assumptions")},
        {"selectionLabels", Json::object()}, {"derived", Json::object()}, {"readouts", Json::array()}, {"evaluationStatus", "ready"},
        {"ruleSource", "ai_authored"}, {"resultSource", "interpreted_ai_rules"}, {"scoringEligible", false}};
    for (const auto& item : config.at("variables")) if (item.at("control") == "select") {
        const auto id = item.at("id").get<std::string>();
        result["selectionLabels"][id] = item.at("options").at(static_cast<std::size_t>(env.at(id)));
    }
    if (hasTextInputs) {
        const auto& inputs = config.at("textInputs");
        const auto& answers = state.at("textValues");
        require(answers.is_object() && answers.size() == inputs.size(), "文字回答数量不符");
        auto& studentText = result["studentText"] = Json::object();
        for (const auto& input : inputs) {
            const auto id = input.at("id").get<std::string>();
            const auto& answer = answers.at(id);
            validateStudentText(answer);
            studentText[id] = {{"label", input.at("label")}, {"text", answer}};
        }
    }
    try {
        int budget = 8192;
        for (const auto& item : config.at("derived")) {
            const auto id = item.at("id").get<std::string>(); env[id] = evaluate(item.at("expr"), env, budget); result["derived"][id] = env[id];
        }
        for (const auto& item : config.at("readouts")) result["readouts"].push_back({{"label", item.at("label")},
            {"value", evaluate(item.at("expr"), env, budget)}, {"unit", item.value("unit", "")}});
        // 绘图表达式也检查定义域，不能让显示失败被误报为成功。
        for (const auto& item : config.at("scene")) {
            if (item.contains("when") && evaluate(item.at("when"), env, budget) == 0) continue;
            for (const auto* key : {"x", "y", "x2", "y2", "r", "width", "height"}) if (item.contains(key)) {
                const double value = evaluate(item.at(key), env, budget);
                if (std::string(key) == "r" || std::string(key) == "width" || std::string(key) == "height") require(value >= 0, "图形尺寸不能为负");
            }
            if (item.contains("points")) for (const auto& point : item.at("points")) for (const auto& coord : point) evaluate(coord, env, budget);
        }
    } catch (const std::invalid_argument& error) {
        result["evaluationStatus"] = "error"; result["error"] = error.what();
        result["derived"] = Json::object(); result["readouts"] = Json::array();
    }
    return result;
}
} // namespace gangyi
