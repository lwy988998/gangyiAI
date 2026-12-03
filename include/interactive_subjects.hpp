#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace gangyi {

inline bool isSubjectLab(const std::string& type) {
    static const std::set<std::string> types = {"cell_lab", "history_lab", "climate_lab", "annotation_lab", "sentence_lab", "algorithm_lab"};
    return types.count(type) != 0;
}

inline int subjectInteger(const nlohmann::json& value, int low, int high) {
    if (!value.is_number_integer() || value < low || value > high) throw std::invalid_argument("学科互动参数须为范围内整数");
    return value.get<int>();
}

inline std::vector<std::string> cellParts(const std::string& type) {
    auto parts = std::vector<std::string>{"membrane", "cytoplasm", "nucleus", "mitochondrion"};
    if (type == "plant") parts.insert(parts.end(), {"wall", "chloroplast", "vacuole"});
    return parts;
}

inline const nlohmann::json& cellFacts() {
    // 自编简述，依据 OpenStax Biology 2e 4.3；不是按比例的完整细胞模型。
    static const nlohmann::json facts = {
        {"membrane", {"细胞膜", "选择性地调节物质进出；植物细胞也有细胞膜。"}},
        {"cytoplasm", {"细胞质", "细胞膜以内、细胞核以外的区域，包含细胞质基质与多种细胞器。"}},
        {"nucleus", {"细胞核", "含有大部分遗传物质；此处展示有细胞核的典型真核细胞。"}},
        {"mitochondrion", {"线粒体", "参与细胞呼吸和ATP生成；植物细胞也有线粒体。"}},
        {"wall", {"细胞壁", "位于细胞膜外，提供支持与保护；典型植物细胞具有细胞壁。"}},
        {"chloroplast", {"叶绿体", "在绿色植物的光合细胞中参与光合作用；不是所有植物细胞都有叶绿体。"}},
        {"vacuole", {"中央液泡", "成熟植物细胞中常见的大型液泡参与储存及维持膨压。"}}
    };
    return facts;
}

inline const nlohmann::json& historyFacts() {
    // 日期按 NASA Apollo 11 任务资料核对；时间先后不等于因果证明。
    static const nlohmann::json facts = {
        {"launch", {{"label", "阿波罗11号发射"}, {"date", "1969-07-16"}}},
        {"landing", {{"label", "登月舱着陆月面"}, {"date", "1969-07-20"}}},
        {"return", {{"label", "指令舱返回地球溅落"}, {"date", "1969-07-24"}}}
    };
    return facts;
}

inline bool historyDateValid(const std::string& date) {
    if ((date.size() == 4 && date[0] != '-') || (date.size() == 5 && date[0] == '-')) {
        const auto digits = date.substr(date[0] == '-' ? 1 : 0);
        return std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; }) && digits != "0000";
    }
    if (date.size() != 10 || date[4] != '-' || date[7] != '-') return false;
    for (std::size_t i = 0; i < date.size(); ++i)
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) return false;
    const int year = std::stoi(date.substr(0, 4)), month = std::stoi(date.substr(5, 2)), day = std::stoi(date.substr(8, 2));
    if (year < 1 || month < 1 || month > 12) return false;
    const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day >= 1 && day <= days[month - 1] + (month == 2 && leap ? 1 : 0);
}

inline std::pair<int, int> historyDateRange(const std::string& date) {
    if (!historyDateValid(date)) throw std::invalid_argument("历史日期无效");
    // 只用于先后比较，不是实际天数；历史纪年不设公元零年。
    if (date.size() < 10) {
        const auto base = std::stoi(date) * 372;
        return {base + 1, base + 372};
    }
    const auto key = std::stoi(date.substr(0, 4)) * 372 + (std::stoi(date.substr(5, 2)) - 1) * 31 + std::stoi(date.substr(8, 2));
    return {key, key};
}

inline bool historySourceUrlValid(const std::string& url) {
    if (url.size() > 2048 || url.compare(0, 8, "https://") != 0) return false;
    for (const unsigned char c : url) if (c <= 32 || c >= 127 || c == '\\') return false;
    const auto host = url.substr(8, url.find_first_of("/?#", 8) - 8);
    const auto alphanumeric = [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
    if (host.empty() || host.find('.') == std::string::npos || !alphanumeric(host.front()) || !alphanumeric(host.back())) return false;
    return std::all_of(host.begin(), host.end(), [&](unsigned char c) { return alphanumeric(c) || c == '.' || c == '-'; });
}

inline nlohmann::json historyDatasetFacts(const nlohmann::json& config) {
    using Json = nlohmann::json;
    const auto dataset = config.value("datasetId", "apollo11");
    if (dataset == "apollo11") {
        if (config.contains("events")) throw std::invalid_argument("课程事件须显式使用course_events资料集");
        auto facts = historyFacts();
        for (auto& item : facts.items()) item.value()["sourceUrl"] = "https://www.nasa.gov/mission/apollo-11/";
        return facts;
    }
    if (dataset != "course_events") throw std::invalid_argument("历史资料集尚未注册");
    const auto& events = config.at("events");
    if (!events.is_array() || events.size() < 2 || events.size() > 12) throw std::invalid_argument("课程时间轴需要2至12个事件");
    Json facts = Json::object();
    for (const auto& event : events) {
        if (!event.is_object() || event.size() != 4) throw std::invalid_argument("历史事件须包含id、label、date、sourceUrl");
        for (const auto& key : {"id", "label", "date", "sourceUrl"})
            if (!event.contains(key) || !event.at(key).is_string()) throw std::invalid_argument("历史事件字段须为文字");
        const auto id = event.at("id").get<std::string>(), label = event.at("label").get<std::string>();
        if (id.empty() || id.size() > 40 || !std::all_of(id.begin(), id.end(), [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        }) || facts.contains(id)) throw std::invalid_argument("历史事件标识重复或无效");
        if (label.empty() || label.size() > 480 || label.find_first_not_of(" \t\r\n") == std::string::npos ||
            !historyDateValid(event.at("date")) || !historySourceUrlValid(event.at("sourceUrl")))
            throw std::invalid_argument("历史事件标题、日期或来源链接无效；日期支持公元年月日、YYYY或公元前-YYYY，不设零年，来源须为HTTPS链接");
        facts[id] = {{"label", label}, {"date", event.at("date")}, {"sourceUrl", event.at("sourceUrl")}};
    }
    return facts;
}

inline nlohmann::json checkedClimateSeries(const nlohmann::json& source) {
    const auto dataset = source.value("datasetId", "illustrative_north");
    if (dataset == "illustrative_north") {
        for (const auto& key : {"stationName", "year", "sourceUrl", "temperaturesC", "precipitationMm"})
            if (source.contains(key)) throw std::invalid_argument("站点数据须显式使用course_station资料集");
        return {{"temperaturesC",{2,4,8,14,19,23,26,25,21,15,9,4}},
                {"precipitationMm",{30,35,50,75,110,150,180,160,100,65,40,25}}, {"dataKind","illustrative_not_observed"}};
    }
    if (dataset != "course_station") throw std::invalid_argument("气候数据集尚未注册");
    const auto station = source.at("stationName").get<std::string>(), url = source.at("sourceUrl").get<std::string>();
    if (station.empty() || station.size() > 240 || station.find_first_not_of(" \t\r\n") == std::string::npos || !historySourceUrlValid(url))
        throw std::invalid_argument("站点名称或HTTPS来源链接无效");
    const int year = subjectInteger(source.at("year"), 1, 9999);
    for (const auto& key : {"temperaturesC", "precipitationMm"}) {
        const auto& values = source.at(key);
        if (!values.is_array() || values.size() != 12) throw std::invalid_argument("站点月数据须为十二项，缺测须显式填null");
        for (const auto& value : values) {
            if (value.is_null()) continue;
            const bool temperature = std::string(key) == "temperaturesC";
            if (!value.is_number() || !std::isfinite(value.get<double>()) || value < (temperature ? -100 : 0) || value > (temperature ? 100 : 20000))
                throw std::invalid_argument("站点月数据超出组件数值范围，不能以文字、布尔或负降水代替缺测");
        }
    }
    return {{"stationName",station},{"year",year},{"sourceUrl",url},{"temperaturesC",source.at("temperaturesC")},
            {"precipitationMm",source.at("precipitationMm")},{"dataKind","course_provided_not_verified"},
            {"aggregation","monthly_mean_temperature_and_monthly_total_precipitation"}};
}

inline nlohmann::json subjectFragments(const nlohmann::json& value) {
    if (!value.is_array() || value.size() < 2 || value.size() > 16) throw std::invalid_argument("文本互动需要2至16个片段");
    std::size_t total = 0;
    for (const auto& item : value) {
        if (!item.is_string()) throw std::invalid_argument("文本片段须为文字");
        const auto text = item.get<std::string>(); total += text.size();
        if (text.empty() || text.size() > 240 || text.find_first_not_of(" \t\r\n") == std::string::npos)
            throw std::invalid_argument("文本片段为空或超过240字节");
    }
    if (total > 2400) throw std::invalid_argument("文本互动总长度超过2400字节");
    return value;
}

inline std::string annotationPassage(const nlohmann::json& fragments) {
    std::string text;
    for (const auto& fragment : fragments) text += fragment.get<std::string>();
    return text;
}

inline std::vector<std::size_t> annotationOffsets(const std::string& text) {
    // 选区采用 Unicode 码点索引，避免中文和 emoji 的 UTF-8 字节偏移不一致。
    nlohmann::json(text).dump();
    std::vector<std::size_t> offsets;
    for (std::size_t i = 0; i < text.size(); ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) offsets.push_back(i);
    offsets.push_back(text.size());
    return offsets;
}

inline nlohmann::json checkedAnnotationSelections(const nlohmann::json& fragments, const nlohmann::json& selections) {
    const auto offsets = annotationOffsets(annotationPassage(fragments));
    if (!selections.is_array() || selections.size() > 16) throw std::invalid_argument("原文选区最多16条");
    for (const auto& item : selections) {
        if (!item.is_object() || item.size() != 4 || !item.contains("start") || !item.contains("end") ||
            !item.contains("label") || !item.value("reason", nlohmann::json()).is_string())
            throw std::invalid_argument("选区只接受起止位置、类别和阅读理由");
        const int start = subjectInteger(item.at("start"), 0, int(offsets.size()) - 2);
        const int end = subjectInteger(item.at("end"), start + 1, int(offsets.size()) - 1);
        (void)end;
        subjectInteger(item.at("label"), 1, 3);
        if (item.at("reason").get<std::string>().size() > 480) throw std::invalid_argument("标注理由超过480字节");
    }
    return selections;
}

inline nlohmann::json binarySearchSteps(const std::vector<int>& values, int target) {
    using Json = nlohmann::json;
    int low = 0, high = int(values.size()) - 1;
    Json steps = Json::array({{{"low",low},{"high",high},{"comparedIndices",Json::array()},
        {"foundIndex",nullptr},{"finished",false}}});
    while (low <= high) {
        const int middle = low + (high - low) / 2;
        const bool found = values[middle] == target;
        if (!found) {
            if (values[middle] < target) low = middle + 1;
            else high = middle - 1;
        }
        steps.push_back({{"low",low},{"high",high},{"comparedIndices",{middle}},
            {"foundIndex",found ? Json(middle) : Json(nullptr)},{"finished",found || low > high}});
        if (found) break;
    }
    return steps;
}

inline nlohmann::json checkedSubjectConfig(const nlohmann::json& source) {
    using Json = nlohmann::json;
    const auto type = source.value("type", "");
    if (!isSubjectLab(type) || source.value("schemaVersion", Json(1)) != 1) throw std::invalid_argument("学科互动类型或协议版本无效");
    Json result = {{"type", type}, {"schemaVersion", 1}};
    if (type == "cell_lab") {
        const auto cellType = source.value("cellType", "plant");
        if (cellType != "plant" && cellType != "animal") throw std::invalid_argument("只支持典型植物或动物真核细胞");
        const auto part = source.value("selectedPart", "nucleus");
        const auto parts = cellParts(cellType);
        if (std::find(parts.begin(), parts.end(), part) == parts.end()) throw std::invalid_argument("此细胞示意中没有该结构");
        result["cellType"] = cellType; result["selectedPart"] = part;
    } else if (type == "history_lab") {
        const auto facts = historyDatasetFacts(source);
        result["datasetId"] = source.value("datasetId", "apollo11");
        const bool custom = result.at("datasetId") == "course_events";
        Json defaults = Json::array({"landing", "return", "launch"});
        if (custom) {
            result["events"] = source.at("events"); defaults = Json::array();
            for (const auto& event : source.at("events")) defaults.push_back(event.at("id"));
        }
        const auto order = source.value("order", defaults);
        if (!order.is_array() || order.size() != facts.size()) throw std::invalid_argument("事件顺序须包含当前资料的全部事件");
        std::set<std::string> seen;
        for (const auto& id : order) if (!id.is_string() || !facts.contains(id.get<std::string>()) || !seen.insert(id.get<std::string>()).second)
            throw std::invalid_argument("历史事件重复或未知");
        const auto selected = source.value("selectedEvent", custom ? defaults.at(0).get<std::string>() : "landing");
        if (!seen.count(selected)) throw std::invalid_argument("所选事件不在当前资料中");
        result["order"] = order; result["selectedEvent"] = selected;
    } else if (type == "climate_lab") {
        const auto series = checkedClimateSeries(source);
        result["datasetId"] = source.value("datasetId", "illustrative_north");
        if (result.at("datasetId") == "course_station")
            for (const auto& key : {"stationName", "year", "sourceUrl", "temperaturesC", "precipitationMm"}) result[key] = series.at(key);
        result["month"] = subjectInteger(source.value("month", Json(1)), 1, 12);
        result["compareMonth"] = subjectInteger(source.value("compareMonth", Json(7)), 1, 12);
    } else if (type == "annotation_lab" || type == "sentence_lab") {
        result["fragments"] = subjectFragments(source.at("fragments"));
        const auto key = type == "annotation_lab" ? "marks" : "roles";
        const int maximum = type == "annotation_lab" ? 3 : 4;
        const auto values = source.value(key, Json(std::vector<int>(result.at("fragments").size(), 0)));
        if (!values.is_array() || values.size() != result.at("fragments").size()) throw std::invalid_argument("标注数量须与原文片段一致");
        for (const auto& value : values) subjectInteger(value, 0, maximum);
        result[key] = values;
        if (type == "annotation_lab") {
            const auto mode = source.value("mode", "fragments");
            if (mode == "selection") {
                result["mode"] = mode;
                result["selections"] = checkedAnnotationSelections(result.at("fragments"), source.value("selections", Json::array()));
            } else if (mode != "fragments") throw std::invalid_argument("阅读标注模式无效");
        }
    } else {
        const auto values = source.value("values", Json::array({5, 2, 4, 1}));
        if (!values.is_array() || values.size() < 2 || values.size() > 8) throw std::invalid_argument("算法数组需要2至8项");
        for (const auto& value : values) subjectInteger(value, 0, 99);
        result["values"] = values;
        const auto algorithm = source.value("algorithm", "bubble_sort");
        int maximum = int(values.size() * (values.size() - 1) / 2);
        if (algorithm == "binary_search") {
            const auto ordered = values.get<std::vector<int>>();
            if (!std::is_sorted(ordered.begin(), ordered.end())) throw std::invalid_argument("二分查找需要升序排列的数组");
            result["algorithm"] = algorithm;
            result["target"] = subjectInteger(source.at("target"), 0, 99);
            maximum = int(binarySearchSteps(ordered, result.at("target")).size()) - 1;
        } else if (algorithm != "bubble_sort") throw std::invalid_argument("算法尚未注册");
        result["step"] = subjectInteger(source.value("step", Json(0)), 0, maximum);
    }
    return result;
}

inline std::set<std::string> subjectStateFields(const std::string& type) {
    if (type == "cell_lab") return {"cellType", "selectedPart"};
    if (type == "history_lab") return {"order", "selectedEvent"};
    if (type == "climate_lab") return {"month", "compareMonth"};
    if (type == "annotation_lab") return {"marks"};
    if (type == "sentence_lab") return {"roles"};
    return {"step"};
}

inline nlohmann::json checkedSubjectObservation(const nlohmann::json& source, const nlohmann::json& state, int version) {
    using Json = nlohmann::json;
    const auto config = checkedSubjectConfig(source);
    const auto type = config.at("type").get<std::string>();
    if (version < 1 || !state.is_object() || !state.value("schemaVersion", Json()).is_number_integer() || state.at("schemaVersion") != 1 ||
        !state.value("contentVersion", Json()).is_number_integer() || state.at("contentVersion") != version)
        throw std::invalid_argument("互动状态已过期，请重新探索当前内容");
    const auto fields = config.value("mode", "") == "selection" ? std::set<std::string>{"selections"} : subjectStateFields(type);
    for (const auto& item : state.items()) if (item.key() != "schemaVersion" && item.key() != "contentVersion" && !fields.count(item.key()))
        throw std::invalid_argument("不能上报额外结果、文本、分数或配置");
    auto input = config;
    for (const auto& field : fields) {
        if (!state.contains(field)) throw std::invalid_argument("互动状态缺少操作参数");
        input[field] = state.at(field);
    }
    const auto checked = checkedSubjectConfig(input);
    Json result = state;
    result["kind"] = "exploration"; result["scoringEligible"] = false;
    result["inputSource"] = "browser_report"; result["resultSource"] = "program_calculation";
    if (type == "cell_lab") {
        result["part"] = cellFacts().at(checked.at("selectedPart").get<std::string>());
        result["availableParts"] = cellParts(checked.at("cellType"));
    } else if (type == "history_lab") {
        Json dates = Json::array();
        const auto facts = historyDatasetFacts(checked);
        for (const auto& id : checked.at("order")) dates.push_back(facts.at(id.get<std::string>()).at("date"));
        result["dates"] = dates;
        std::string chronology = "consistent";
        for (std::size_t i = 0; i < dates.size(); ++i) for (std::size_t j = i + 1; j < dates.size(); ++j) {
            const auto first = historyDateRange(dates[i]), second = historyDateRange(dates[j]);
            if (first.first > second.second) chronology = "inconsistent";
            else if (first.second > second.first && chronology != "inconsistent") chronology = "uncertain";
        }
        result["chronology"] = chronology;
        result["chronological"] = chronology == "uncertain" ? Json(nullptr) : Json(chronology == "consistent");
        result["selectedFact"] = facts.at(checked.at("selectedEvent").get<std::string>());
        result["sourceUrl"] = result.at("selectedFact").at("sourceUrl");
        if (checked.at("datasetId") == "apollo11") result["selectedFact"].erase("sourceUrl");
        result["factVerification"] = checked.at("datasetId") == "course_events" ? "course_provided_not_verified" : "curated_source";
    } else if (type == "climate_lab") {
        const auto series = checkedClimateSeries(checked);
        const int index = checked.at("month").get<int>() - 1, compare = checked.at("compareMonth").get<int>() - 1;
        for (const auto& item : {std::make_pair("temperaturesC","temperatureC"),std::make_pair("precipitationMm","precipitationMm")}) {
            const auto& values = series.at(item.first);
            result[item.second] = values[index];
            const auto key = std::string(item.first) == "temperaturesC" ? "temperatureDifferenceC" : "precipitationDifferenceMm";
            result[key] = values[index].is_null() || values[compare].is_null() ? Json(nullptr) : Json(values[index].get<double>() - values[compare].get<double>());
        }
        result["dataKind"] = series.at("dataKind");
        if (checked.at("datasetId") == "course_station")
            for (const auto& key : {"stationName","year","sourceUrl","aggregation"}) result[key] = series.at(key);
    } else if (type == "annotation_lab" || type == "sentence_lab") {
        const std::vector<std::string> labels = type == "annotation_lab" ? std::vector<std::string>{"未标注", "意象", "表达", "疑问"} :
            std::vector<std::string>{"未标注", "主语", "谓语动词", "宾语", "修饰或状语"};
        const auto key = type == "annotation_lab" ? "marks" : "roles";
        result["annotations"] = Json::array();
        if (config.value("mode", "") == "selection") {
            const auto text = annotationPassage(config.at("fragments"));
            const auto offsets = annotationOffsets(text);
            for (const auto& item : checked.at("selections")) {
                const auto start = item.at("start").get<int>(), end = item.at("end").get<int>();
                result["annotations"].push_back({{"start",start},{"end",end},
                    {"text",text.substr(offsets[start], offsets[end] - offsets[start])},
                    {"label",labels.at(item.at("label").get<int>())},{"reason",item.at("reason")}});
            }
            result["interpretation"] = "student_annotation_not_correctness";
            return result;
        }
        for (std::size_t i = 0; i < checked.at(key).size(); ++i) if (checked.at(key).at(i) != 0)
            result["annotations"].push_back({{"index", i}, {"text", config.at("fragments").at(i)}, {"label", labels.at(checked.at(key).at(i).get<int>())}});
        result["interpretation"] = "student_annotation_not_correctness";
    } else if (config.value("algorithm", "") == "binary_search") {
        const auto steps = binarySearchSteps(config.at("values").get<std::vector<int>>(), config.at("target"));
        result.update(steps.at(checked.at("step").get<int>()));
        result["array"] = config.at("values"); result["target"] = config.at("target");
        result["totalSteps"] = steps.size() - 1; result["algorithm"] = "binary_search_ascending";
    } else {
        // 从保存数组重放冒泡排序，浏览器只能报告步数，不能自报排序结果或执行代码。
        auto values = config.at("values").get<std::vector<int>>();
        const int step = checked.at("step"); int count = 0;
        result["comparedIndices"] = Json::array(); result["swapped"] = false;
        for (int end = int(values.size()) - 1; end > 0; --end) for (int index = 0; index < end; ++index) {
            if (count++ >= step) continue;
            const bool swap = values[index] > values[index+1];
            if (swap) std::swap(values[index], values[index+1]);
            result["comparedIndices"] = {index, index+1}; result["swapped"] = swap;
        }
        result["array"] = values; result["totalSteps"] = count; result["finished"] = step == count;
        result["algorithm"] = "bubble_sort_ascending";
    }
    return result;
}

} // namespace gangyi
