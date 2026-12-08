#pragma once

#include "cloze_example_data.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gangyi {

inline const nlohmann::json& clozeExample() {
    static const auto value = nlohmann::json::parse(kClozeExampleJson);
    return value;
}

inline int clozeInteger(const nlohmann::json& value, int low, int high) {
    if (!value.is_number()) throw std::invalid_argument("完形索引与版本须为整数");
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < low || number > high || std::floor(number) != number)
        throw std::invalid_argument("完形索引或版本超出范围");
    return static_cast<int>(number);
}

inline std::string clozeText(const nlohmann::json& value, std::size_t maximum, bool empty = false) {
    if (!value.is_string()) throw std::invalid_argument("原文、词语与理由须为文字");
    const auto text = value.get<std::string>();
    if ((!empty && text.empty()) || text.size() > maximum || std::any_of(text.begin(), text.end(), [](unsigned char c) {
        return (c < 32 && c != '\n' && c != '\r' && c != '\t') || c == 127;
    })) throw std::invalid_argument("原文、词语或理由为空、过长或含控制字符");
    return text;
}

inline std::string clozeOptionId(const nlohmann::json& value) {
    const auto id = clozeText(value, 48);
    if (!std::all_of(id.begin(), id.end(), [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-'; })) throw std::invalid_argument("词项标识须为ASCII字母数字或下划线连字符");
    return id;
}

inline std::string clozeEntryText(const nlohmann::json& value) {
    const auto text = clozeText(value,120,true);
    if (text.find_first_of("\r\n\t") != std::string::npos || text.find(u8"\u0085") != std::string::npos ||
        text.find(u8"\u2028") != std::string::npos || text.find(u8"\u2029") != std::string::npos)
        throw std::invalid_argument("每空填写须为单行文字，不能含换行或制表符");
    return text;
}

inline bool clozeEntryFilled(const std::string& text) {
    // Unicode17 White_Space中的单行空格；原始输入不裁剪或改写。
    // https://www.unicode.org/Public/17.0.0/ucd/PropList.txt
    static constexpr std::array<std::string_view,17> spaces = {" ",u8"\u00a0",u8"\u1680",u8"\u2000",u8"\u2001",u8"\u2002",
        u8"\u2003",u8"\u2004",u8"\u2005",u8"\u2006",u8"\u2007",u8"\u2008",u8"\u2009",u8"\u200a",u8"\u202f",u8"\u205f",u8"\u3000"};
    for (std::size_t offset=0;offset<text.size();) {
        bool space=false;
        for (const auto item : spaces) if (text.compare(offset,item.size(),item)==0) { offset+=item.size();space=true;break; }
        if (!space) return true;
    }
    return false;
}

inline void rejectClozeAnswers(const nlohmann::json& value) {
    for (const auto* key : {"answer", "answers", "correctAnswer", "correctAnswers", "solution", "solutions", "score", "expectedChoices", "correctOptionIds", "assessmentCriteria",
        "expectedResponses", "correctResponses", "acceptedAnswers"})
        if (value.contains(key)) throw std::invalid_argument("公开完形配置不能携带标准答案或评分字段");
}

inline nlohmann::json checkedClozeOptions(const nlohmann::json& options, std::size_t maximum) {
    using Json = nlohmann::json;
    if (!options.is_array() || options.size() < 2 || options.size() > maximum)
        throw std::invalid_argument("候选词数量不符合当前模式范围");
    Json result = Json::array(); std::set<std::string> ids, texts;
    for (const auto& option : options) {
        if (!option.is_object() || option.size() != 2 || !option.contains("id") || !option.contains("text"))
            throw std::invalid_argument("词项只接受标识与文字，不能带正确性字段");
        const auto id = clozeOptionId(option.at("id")), text = clozeText(option.at("text"), 120);
        if (!ids.insert(id).second || !texts.insert(text).second || static_cast<unsigned char>(text.front()) <= 32 ||
            static_cast<unsigned char>(text.back()) <= 32 || std::any_of(text.begin(), text.end(), [](unsigned char c) { return c < 32; }))
            throw std::invalid_argument("同一候选组的词项重复或含首尾空白、控制字符");
        result.push_back({{"id", id}, {"text", text}});
    }
    return result;
}

inline nlohmann::json checkedClozeConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    if (!source.is_object() || source.value("type", "") != "cloze_lab") throw std::invalid_argument("完形组件类型无效");
    rejectClozeAnswers(source);
    clozeInteger(source.value("schemaVersion", Json(1)), 1, 1);
    const auto dataset = source.value("datasetId", std::string(kClozeExampleId));
    if (dataset != kClozeExampleId && dataset != "course_cloze") throw std::invalid_argument("完形资料集未注册");
    const bool course = dataset == "course_cloze";
    const auto mode = source.value("mode", std::string("word_bank"));
    if (mode != "word_bank" && mode != "multiple_choice" && mode != "free_text") throw std::invalid_argument("完形填写模式未注册");
    const bool independent = mode == "multiple_choice";
    const bool freeText = mode == "free_text";
    if (freeText && (!course || source.contains("options") || source.contains("gapOptions") || source.contains("allowReuse")))
        throw std::invalid_argument("自由填写须使用课程原文，不能混入候选词或复用设置");
    if (independent && (!course || source.contains("options") || source.contains("allowReuse")))
        throw std::invalid_argument("逐空独立选项须使用课程材料，不能混入共享词库或复用设置");
    if (!independent && source.contains("gapOptions")) throw std::invalid_argument("共享词库不能混入逐空选项");
    const auto& preset = clozeExample();
    const auto fragments = source.value("fragments", course ? Json() : preset.at("fragments"));
    if (!fragments.is_array() || fragments.size() < 2 || fragments.size() > 21) throw std::invalid_argument("完形须有2至21个原文片段，空位位于相邻片段之间");
    Json checkedFragments = Json::array(); std::size_t total = 0;
    for (const auto& value : fragments) { const auto text = clozeText(value, 800, true); total += text.size(); checkedFragments.push_back(text); }
    if (total == 0 || total > 16000) throw std::invalid_argument("原文总长度为空或超过范围");
    Json checkedOptions = Json::array(), gapOptions = Json::array();
    if (independent) {
        const auto supplied = source.value("gapOptions", Json());
        if (!supplied.is_array() || supplied.size() != checkedFragments.size() - 1)
            throw std::invalid_argument("每个空位须有一组独立候选词");
        for (const auto& options : supplied) gapOptions.push_back(checkedClozeOptions(options, 6));
    } else if (!freeText) {
        checkedOptions = checkedClozeOptions(source.value("options", course ? Json() : preset.at("options")), 24);
    }
    const auto reuse = source.value("allowReuse", Json(false));
    if (!independent && !freeText && (!reuse.is_boolean() || (!reuse.get<bool>() && checkedOptions.size() < checkedFragments.size() - 1)))
        throw std::invalid_argument("重复使用设置无效或不重复词库无法覆盖空位");
    const auto label = clozeText(source.value("sourceLabel", course ? Json() : preset.at("sourceLabel")), 240);
    const auto url = source.value("sourceUrl", Json());
    if (!url.is_null()) {
        const auto text = clozeText(url, 2048);
        if (text.size() < 9 || text.rfind("https://", 0) != 0 || text.find(' ') != std::string::npos ||
            text.find('\\') != std::string::npos || std::any_of(text.begin(), text.end(), [](unsigned char c) { return c < 32; }))
            throw std::invalid_argument("材料链接须为HTTPS链接");
    }
    const auto reference = course ? Json() : preset.at("referenceUrl");
    if (source.value("referenceUrl", reference) != reference) throw std::invalid_argument("不能冒用示例语法参考");
    if (!course && (checkedFragments != preset.at("fragments") || checkedOptions != preset.at("options") || label != preset.at("sourceLabel") || !url.is_null()))
        throw std::invalid_argument("课程材料须显式使用course_cloze，不能冒充自编示例");
    Json result = {{"type", "cloze_lab"}, {"schemaVersion", 1}, {"datasetId", dataset}, {"mode", mode}, {"fragments", checkedFragments},
        {"sourceLabel", label}, {"sourceUrl", url}, {"referenceUrl", reference}};
    if (independent) result["gapOptions"] = gapOptions;
    else if (!freeText) { result["options"] = checkedOptions; result["allowReuse"] = reuse; }
    return result;
}

inline nlohmann::json checkedClozeObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedClozeConfig(source);
    if (version < 1 || !state.is_object() || state.size() != 5 || !state.contains("schemaVersion") || !state.contains("contentVersion") ||
        !state.contains("choices") || !state.contains("reasons") || !state.contains("focusedGap"))
        throw std::invalid_argument("完形状态缺失或含原文、词库、结果、成绩");
    clozeInteger(state.at("schemaVersion"), 1, 1); clozeInteger(state.at("contentVersion"), version, version);
    const int count = static_cast<int>(config.at("fragments").size()) - 1;
    const bool independent = config.at("mode") == "multiple_choice";
    const bool freeText = config.at("mode") == "free_text";
    if (!state.at("choices").is_array() || state.at("choices").size() != static_cast<std::size_t>(count) ||
        !state.at("reasons").is_array() || state.at("reasons").size() != static_cast<std::size_t>(count))
        throw std::invalid_argument("选择与理由数量须和原文空位一致");
    clozeInteger(state.at("focusedGap"), 0, count - 1);
    int filled = 0; Json gaps = Json::array(); std::set<std::string> used;
    std::string passage = config.at("fragments").at(0).get<std::string>();
    for (int index = 0; index < count; ++index) {
        const auto choice = state.at("choices").at(index);
        Json chosenText = nullptr;
        if (!choice.is_null() && freeText) {
            const auto entered = clozeEntryText(choice);
            chosenText = entered;
            if (clozeEntryFilled(entered)) ++filled;
        } else if (!choice.is_null()) {
            const auto id = clozeOptionId(choice);
            if (!independent && !config.at("allowReuse").get<bool>() && !used.insert(id).second) throw std::invalid_argument("当前词库每项最多使用一次");
            const auto& options = independent ? config.at("gapOptions").at(index) : config.at("options");
            for (const auto& option : options) if (option.at("id") == id) chosenText = option.at("text");
            if (chosenText.is_null()) throw std::invalid_argument("选择不属于当前空位的固定候选");
            ++filled;
        }
        const auto reason = clozeText(state.at("reasons").at(index), 480, true);
        if (freeText) gaps.push_back({{"gapIndex",index},{"enteredText",choice},{"reason",reason},
            {"status",chosenText.is_string() && clozeEntryFilled(chosenText.get<std::string>()) ? "filled_unassessed" : "unfilled"}});
        else gaps.push_back({{"gapIndex", index}, {"optionId", choice}, {"selectedText", chosenText}, {"reason", reason},
            {"status", choice.is_null() ? "unselected" : "selected_unassessed"}});
        passage += chosenText.is_null() ? (freeText ? "[未填写]" : "[未选择]") : chosenText.get<std::string>();
        passage += config.at("fragments").at(index + 1).get<std::string>();
    }
    Json result = state;
    result["datasetId"] = config.at("datasetId"); result["sourceFragments"] = config.at("fragments");
    result["mode"] = config.at("mode"); result["gaps"] = gaps;
    if (independent) result["gapOptions"] = config.at("gapOptions");
    else if (!freeText) { result["wordBank"] = config.at("options"); result["allowReuse"] = config.at("allowReuse"); }
    result["passageWithChoices"] = passage; result["filledCount"] = filled; result["gapCount"] = count; result["allFilled"] = filled == count;
    result["correctness"] = nullptr; result["reasonSource"] = "student_explanation_unverified";
    result["sourceLabel"] = config.at("sourceLabel"); result["sourceUrl"] = config.at("sourceUrl"); result["referenceUrl"] = config.at("referenceUrl");
    result["dataKind"] = config.at("datasetId") == "course_cloze" ? "course_provided_text_not_verified" : "self_authored_teaching_example";
    result["kind"] = "exploration"; result["scoringEligible"] = false; result["inputSource"] = "browser_report";
    result["resultSource"] = freeText ? "program_bound_text_and_student_entries" : "program_bound_text_and_selections";
    return result;
}

} // namespace gangyi
