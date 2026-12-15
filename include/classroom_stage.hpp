#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace gangyi {

// 校验并归一化课堂舞台导演动作、多智能体发言剧本、共享白板及轻量 PBL 里程碑配置。
inline std::string stageRequiredText(const nlohmann::json& obj, const std::string& key, std::size_t maxBytes) {
    if (!obj.is_object() || !obj.contains(key) || !obj.at(key).is_string())
        throw std::invalid_argument("舞台指令缺少有效文本字段：" + key);
    const auto& value = obj.at(key).get_ref<const std::string&>();
    if (value.empty() || value.size() > maxBytes)
        throw std::invalid_argument("舞台指令文本字段长度无效：" + key);
    return value;
}

inline std::string stageOptionalText(const nlohmann::json& obj, const std::string& key, std::size_t maxBytes) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) return {};
    if (!obj.at(key).is_string())
        throw std::invalid_argument("舞台指令可选文本字段格式无效：" + key);
    const auto& value = obj.at(key).get_ref<const std::string&>();
    if (value.size() > maxBytes)
        throw std::invalid_argument("舞台指令文本字段过长：" + key);
    return value;
}

inline double stageCoord(const nlohmann::json& obj, const std::string& key, double fallback) {
    if (!obj.contains(key) || obj.at(key).is_null()) return fallback;
    if (!obj.at(key).is_number()) throw std::invalid_argument("舞台坐标必须为数字");
    const double v = obj.at(key).get<double>();
    if (!std::isfinite(v) || v < 0.0 || v > 100.0)
        throw std::invalid_argument("舞台相对坐标必须在 0 到 100 之间");
    return v;
}

inline void attachStageAuthorOptional(nlohmann::json& out, const nlohmann::json& src) {
    const auto authorName = stageOptionalText(src, "authorName", 60);
    const auto authorRole = stageOptionalText(src, "authorRole", 24);
    if (!authorName.empty()) out["authorName"] = authorName;
    if (!authorRole.empty()) {
        if (authorRole != "teacher" && authorRole != "peer" && authorRole != "assistant")
            throw std::invalid_argument("舞台作者角色无效：" + authorRole);
        out["authorRole"] = authorRole;
    }
}

inline nlohmann::json checkedCastMember(const nlohmann::json& member) {
    using Json = nlohmann::json;
    if (!member.is_object()) throw std::invalid_argument("课堂角色成员须为对象");
    const auto role = stageRequiredText(member, "role", 24);
    if (role != "teacher" && role != "peer" && role != "assistant")
        throw std::invalid_argument("课堂角色类型必须为 teacher、peer 或 assistant");
    const auto defaultAccent = role == "teacher" ? std::string("blue") : role == "peer" ? std::string("teal") : std::string("purple");
    const auto accent = stageOptionalText(member, "accent", 24);
    if (!accent.empty() && accent != "blue" && accent != "teal" && accent != "purple")
        throw std::invalid_argument("课堂角色主题色无效");
    int variant = member.value("avatarVariant", 0);
    if (!member.value("avatarVariant", Json(0)).is_number_integer() || variant < 0 || variant > 3)
        throw std::invalid_argument("课堂角色头像编号必须在 0 到 3 之间");
    Json out = {
        {"id", stageRequiredText(member, "id", 64)},
        {"name", stageRequiredText(member, "name", 60)},
        {"role", role},
        {"persona", stageOptionalText(member, "persona", 240)},
        {"styleTag", stageOptionalText(member, "styleTag", 48)},
        {"avatarVariant", variant},
        {"accent", accent.empty() ? defaultAccent : accent}
    };
    return out;
}

inline nlohmann::json checkedClassroomCast(const nlohmann::json& cast) {
    using Json = nlohmann::json;
    if (cast.is_null()) return Json::array();
    if (!cast.is_array() || cast.empty() || cast.size() > 6)
        throw std::invalid_argument("课堂角色阵容须包含 1 至 6 名角色");
    Json out = Json::array();
    std::set<std::string> ids;
    for (const auto& m : cast) {
        auto clean = checkedCastMember(m);
        const auto id = clean.at("id").get<std::string>();
        if (!ids.insert(id).second) throw std::invalid_argument("课堂角色标识重复：" + id);
        out.push_back(std::move(clean));
    }
    return out;
}

inline nlohmann::json checkedWhiteboardStep(const nlohmann::json& step) {
    using Json = nlohmann::json;
    if (!step.is_object()) throw std::invalid_argument("白板步骤必须为对象");
    const auto kind = stageRequiredText(step, "kind", 24);
    if (kind != "formula" && kind != "text" && kind != "arrow" &&
        kind != "box" && kind != "axis" && kind != "clear")
        throw std::invalid_argument("白板步骤类型不支持：" + kind);
    Json normalized = {{"kind", kind}};
    if (kind != "clear") {
        normalized["stepId"] = stageRequiredText(step, "stepId", 100);
        const auto title = stageOptionalText(step, "title", 200);
        if (!title.empty()) normalized["title"] = title;
        const auto text = stageOptionalText(step, "text", 2000);
        if (!text.empty()) normalized["text"] = text;
        if (title.empty() && text.empty() && kind != "axis")
            throw std::invalid_argument("白板步骤需要标题或内容");
        normalized["x"] = stageCoord(step, "x", 12.0);
        normalized["y"] = stageCoord(step, "y", 18.0);
        if (kind == "arrow") {
            normalized["toX"] = stageCoord(step, "toX", 72.0);
            normalized["toY"] = stageCoord(step, "toY", 48.0);
        }
        const auto color = stageOptionalText(step, "color", 32);
        if (!color.empty()) normalized["color"] = color;
        attachStageAuthorOptional(normalized, step);
    } else {
        const auto stepId = stageOptionalText(step, "stepId", 100);
        normalized["stepId"] = stepId.empty() ? std::string("clear") : stepId;
    }
    return normalized;
}

inline nlohmann::json checkedWhiteboardAnnotations(const nlohmann::json& annotations) {
    using Json = nlohmann::json;
    if (!annotations.is_object()) throw std::invalid_argument("白板标注必须为对象");
    const auto number = [](const Json& value, double minimum, double maximum) {
        if (!value.is_number()) throw std::invalid_argument("白板标注坐标和笔宽必须为数字");
        const auto result = value.get<double>();
        if (!std::isfinite(result) || result < minimum || result > maximum)
            throw std::invalid_argument("白板标注坐标或笔宽超出范围");
        return value;
    };
    const auto requiredText = [](const Json& item, const char* key, std::size_t limit) {
        if (!item.contains(key) || !item.at(key).is_string())
            throw std::invalid_argument(std::string("白板标注缺少文本字段：") + key);
        return stageOptionalText(item, key, limit);
    };
    Json out = Json::object();
    if (annotations.contains("strokes")) {
        const auto& strokes = annotations.at("strokes");
        if (!strokes.is_array() || strokes.size() > 120)
            throw std::invalid_argument("白板标注最多包含 120 条笔画");
        out["strokes"] = Json::array();
        for (const auto& stroke : strokes) {
            const auto id = stageRequiredText(stroke, "id", 160);
            const auto tool = stageRequiredText(stroke, "tool", 16);
            if (tool != "pen" && tool != "highlighter" && tool != "eraser")
                throw std::invalid_argument("白板标注笔画工具无效");
            const auto& points = stroke.at("points");
            if (!points.is_array() || points.size() > 256)
                throw std::invalid_argument("每条白板笔画最多包含 256 个点");
            for (const auto& point : points) {
                if (!point.is_array() || point.size() != 2)
                    throw std::invalid_argument("白板笔画点必须包含两个相对坐标");
                number(point.at(0), 0, 100);
                number(point.at(1), 0, 100);
            }
            out["strokes"].push_back({{"id", id}, {"tool", tool},
                {"color", requiredText(stroke, "color", 32)}, {"width", number(stroke.at("width"), 1, 30)},
                {"points", points}});
        }
    }
    if (annotations.contains("notes")) {
        const auto& notes = annotations.at("notes");
        if (!notes.is_array() || notes.size() > 30)
            throw std::invalid_argument("白板标注最多包含 30 张便签");
        out["notes"] = Json::array();
        for (const auto& note : notes) {
            out["notes"].push_back({{"id", stageRequiredText(note, "id", 160)},
                {"text", requiredText(note, "text", 400)}, {"color", requiredText(note, "color", 32)},
                {"x", number(note.at("x"), 0, 100)}, {"y", number(note.at("y"), 0, 100)}});
        }
    }
    return out;
}

inline nlohmann::json checkedWhiteboard(const nlohmann::json& input) {
    using Json = nlohmann::json;
    if (!input.is_object()) throw std::invalid_argument("共享白板内容须为对象");
    Json out = {{"title", stageOptionalText(input, "title", 200)}, {"steps", Json::array()}};
    if (out.at("title").get<std::string>().empty()) out["title"] = "共享推导白板";
    const auto steps = input.value("steps", Json::array());
    if (input.contains("annotations"))
        out["annotations"] = checkedWhiteboardAnnotations(input.at("annotations"));
    if (!steps.is_array() || steps.size() > 60)
        throw std::invalid_argument("共享白板步骤须为最多 60 项数组");
    std::set<std::string> seenIds;
    for (const auto& step : steps) {
        auto item = checkedWhiteboardStep(step);
        if (item.at("kind") == "clear") {
            out["steps"] = Json::array();
            seenIds.clear();
            continue;
        }
        const auto sid = item.at("stepId").get<std::string>();
        if (!seenIds.insert(sid).second) {
            for (auto& existing : out["steps"]) {
                if (existing.value("stepId", "") == sid) { existing = item; break; }
            }
        } else {
            out["steps"].push_back(std::move(item));
        }
    }
    return out;
}

inline nlohmann::json checkedStageAction(const nlohmann::json& action) {
    using Json = nlohmann::json;
    if (!action.is_object()) throw std::invalid_argument("舞台动作必须为对象");
    const auto type = stageRequiredText(action, "type", 40);
    if (type == "switch_view") {
        const auto view = stageRequiredText(action, "view", 32);
        if (view != "lecture" && view != "slides" && view != "whiteboard" && view != "pbl")
            throw std::invalid_argument("舞台切换视图无效：" + view);
        return {{"type", type}, {"view", view}};
    }
    if (type == "focus_block") {
        return {{"type", type}, {"targetId", stageRequiredText(action, "targetId", 160)}};
    }
    if (type == "spotlight") {
        Json out = {{"type", type}, {"targetId", stageRequiredText(action, "targetId", 160)}};
        const auto excerpt = stageOptionalText(action, "excerpt", 400);
        const auto caption = stageOptionalText(action, "caption", 400);
        if (!excerpt.empty()) out["excerpt"] = excerpt;
        if (!caption.empty()) out["caption"] = caption;
        attachStageAuthorOptional(out, action);
        return out;
    }
    if (type == "laser_point") {
        Json out = {{"type", type}, {"x", stageCoord(action, "x", 50.0)}, {"y", stageCoord(action, "y", 50.0)}};
        const auto targetId = stageOptionalText(action, "targetId", 160);
        const auto label = stageOptionalText(action, "label", 120);
        if (!targetId.empty()) out["targetId"] = targetId;
        if (!label.empty()) out["label"] = label;
        attachStageAuthorOptional(out, action);
        return out;
    }
    if (type == "set_lab_state") {
        const auto mediaId = stageRequiredText(action, "mediaId", 100);
        if (!action.contains("patch") || !action.at("patch").is_object() || action.at("patch").empty())
            throw std::invalid_argument("set_lab_state 缺少非空 patch 对象");
        const auto& patch = action.at("patch");
        if (patch.dump().size() > 8000) throw std::invalid_argument("set_lab_state 参数过大");
        for (const auto* forbidden : {"score", "scoringEligible", "grade", "mastered"}) {
            if (patch.contains(forbidden))
                throw std::invalid_argument("舞台组件操控只能用于探索演示，不能提交成绩字段");
        }
        Json out = {{"type", type}, {"mediaId", mediaId}, {"patch", patch}};
        const auto caption = stageOptionalText(action, "caption", 400);
        if (!caption.empty()) out["caption"] = caption;
        attachStageAuthorOptional(out, action);
        return out;
    }
    if (type == "whiteboard_step") {
        auto step = checkedWhiteboardStep(action);
        step["type"] = "whiteboard_step";
        return step;
    }
    if (type == "speak") {
        Json out = {{"type", type}, {"text", stageRequiredText(action, "text", 1200)}};
        const auto role = stageOptionalText(action, "role", 32);
        if (!role.empty()) {
            if (role != "teacher" && role != "peer" && role != "assistant")
                throw std::invalid_argument("舞台朗读角色无效");
            out["role"] = role;
        }
        return out;
    }
    throw std::invalid_argument("不支持的舞台动作类型：" + type);
}

inline nlohmann::json checkedStageActions(const nlohmann::json& actions, bool ignoreInvalid = false) {
    using Json = nlohmann::json;
    if (actions.is_null()) return Json::array();
    if (!actions.is_array() || actions.size() > 16) {
        if (ignoreInvalid) return Json::array();
        throw std::invalid_argument("舞台动作数组最多包含 16 项");
    }
    Json out = Json::array();
    for (const auto& action : actions) {
        try {
            out.push_back(checkedStageAction(action));
        } catch (const std::invalid_argument&) {
            if (!ignoreInvalid) throw;
        } catch (const Json::exception&) {
            if (!ignoreInvalid) throw;
        }
    }
    return out;
}

inline void applyWhiteboardSteps(nlohmann::json& whiteboard, const nlohmann::json& actions) {
    using Json = nlohmann::json;
    if (!whiteboard.is_object()) whiteboard = {{"title", "共享推导白板"}, {"steps", Json::array()}};
    if (!whiteboard.contains("steps") || !whiteboard.at("steps").is_array()) whiteboard["steps"] = Json::array();
    for (const auto& action : actions) {
        if (!action.is_object() || action.value("type", "") != "whiteboard_step") continue;
        if (action.value("kind", "") == "clear") {
            whiteboard["steps"] = Json::array();
            continue;
        }
        auto step = action;
        step.erase("type");
        const auto sid = step.at("stepId").get<std::string>();
        bool replaced = false;
        for (auto& existing : whiteboard["steps"]) {
            if (existing.is_object() && existing.value("stepId", "") == sid) {
                existing = step;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            if (whiteboard["steps"].size() >= 60) whiteboard["steps"].erase(whiteboard["steps"].begin());
            whiteboard["steps"].push_back(std::move(step));
        }
    }
}

inline nlohmann::json checkedDialogueTurns(const nlohmann::json& turns, bool ignoreInvalidActions = false) {
    using Json = nlohmann::json;
    if (turns.is_null()) return Json::array();
    if (!turns.is_array() || turns.size() > 8)
        throw std::invalid_argument("多智能体课堂单轮剧本最多包含 8 条发言");
    Json out = Json::array();
    for (const auto& turn : turns) {
        if (!turn.is_object()) throw std::invalid_argument("多智能体发言条目必须为对象");
        const auto role = stageRequiredText(turn, "role", 32);
        if (role != "teacher" && role != "peer" && role != "assistant")
            throw std::invalid_argument("多智能体角色必须为 teacher、peer 或 assistant");
        const auto speakerName = stageRequiredText(turn, "speakerName", 80);
        Json item = {
            {"speakerId", stageRequiredText(turn, "speakerId", 64)},
            {"speakerName", speakerName},
            {"role", role},
            {"text", stageRequiredText(turn, "text", 1200)},
            {"callOnStudent", turn.value("callOnStudent", false)}
        };
        const auto actionLabel = stageOptionalText(turn, "actionLabel", 48);
        if (!actionLabel.empty()) item["actionLabel"] = actionLabel;
        if (turn.contains("avatarVariant") && turn.at("avatarVariant").is_number_integer()) {
            const int v = turn.at("avatarVariant").get<int>();
            if (v < 0 || v > 3) throw std::invalid_argument("发言头像编号必须在 0 到 3 之间");
            item["avatarVariant"] = v;
        }
        if (turn.contains("stageActions")) {
            auto actions = checkedStageActions(turn.at("stageActions"), ignoreInvalidActions);
            for (auto& act : actions) {
                if (act.is_object() && act.value("type", "") != "switch_view" && act.value("type", "") != "focus_block") {
                    if (!act.contains("authorName")) act["authorName"] = speakerName;
                    if (!act.contains("authorRole")) act["authorRole"] = role;
                }
            }
            if (!actions.empty()) item["stageActions"] = std::move(actions);
        }
        out.push_back(std::move(item));
    }
    return out;
}

inline nlohmann::json checkedPblConfig(const nlohmann::json& input) {
    using Json = nlohmann::json;
    if (!input.is_object()) throw std::invalid_argument("项目制学习配置必须为对象");
    const auto milestones = input.value("milestones", Json::array());
    if (!milestones.is_array() || milestones.empty() || milestones.size() > 8)
        throw std::invalid_argument("PBL 里程碑需包含 1 至 8 项");
    Json out = {
        {"title", stageRequiredText(input, "title", 240)},
        {"scenario", stageRequiredText(input, "scenario", 2400)},
        {"roleName", stageOptionalText(input, "roleName", 120)},
        {"milestones", Json::array()}
    };
    if (out.at("roleName").get<std::string>().empty()) out["roleName"] = "项目探索者";
    std::set<std::string> ids;
    for (const auto& m : milestones) {
        if (!m.is_object()) throw std::invalid_argument("PBL 里程碑条目无效");
        const auto id = stageRequiredText(m, "id", 80);
        if (!ids.insert(id).second) throw std::invalid_argument("PBL 里程碑标识重复：" + id);
        const auto status = m.value("status", std::string("todo"));
        if (status != "todo" && status != "in_progress" && status != "done")
            throw std::invalid_argument("PBL 里程碑状态无效");
        Json item = {
            {"id", id},
            {"title", stageRequiredText(m, "title", 200)},
            {"goal", stageRequiredText(m, "goal", 600)},
            {"status", status}
        };
        const auto hint = stageOptionalText(m, "deliverableHint", 400);
        const auto sub = stageOptionalText(m, "submission", 2000);
        const auto note = stageOptionalText(m, "mentorNote", 1200);
        if (!hint.empty()) item["deliverableHint"] = hint;
        if (!sub.empty()) item["submission"] = sub;
        if (!note.empty()) item["mentorNote"] = note;
        out["milestones"].push_back(std::move(item));
    }
    return out;
}

}  // namespace gangyi
