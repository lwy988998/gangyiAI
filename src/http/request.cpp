#include "http/request.hpp"

namespace gangyi::http {

namespace {

std::string queryValueFromUrl(const std::string& url, const std::string& key) {
    const std::string needle = key + "=";
    const auto queryStart = url.find('?');
    if (queryStart == std::string::npos) return {};
    auto position = url.find(needle, queryStart + 1);
    while (position != std::string::npos) {
        if (position == queryStart + 1 || url[position - 1] == '&') {
            const auto start = position + needle.size();
            const auto end = url.find('&', start);
            return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
        }
        position = url.find(needle, position + needle.size());
    }
    return {};
}

}  // namespace

// 查询参数百分号编码，保证课程 ID 与复习 ID 可安全拼进链接。
std::string queryValue(const std::string& value) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size());
    for (const unsigned char character : value) {
        const bool plain = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') || character == '-' || character == '_' ||
            character == '.' || character == '~';
        if (plain) {
            encoded.push_back(static_cast<char>(character));
        } else {
            encoded.push_back('%');
            encoded.push_back(kHex[character >> 4]);
            encoded.push_back(kHex[character & 0x0F]);
        }
    }
    return encoded;
}

// 各题型共用同一身份参数，恢复和重试时保留巩固课作用域。
nlohmann::json questionRequestBody(const crow::request& req) {
    const auto value = [&req](const char* name) {
        const char* raw = req.url_params.get(name);
        return std::string(raw ? raw : "");
    };
    nlohmann::json body = {{"courseId", value("courseId")},
        {"phaseIndex", value("phaseIndex").empty() ? 1 : std::stoi(value("phaseIndex"))}, {"topicIndex", value("topicIndex").empty() ? 1 : std::stoi(value("topicIndex"))}};
    for (const auto* name : {"kind", "lessonTaskId", "lessonId", "topicId", "reviewId"})
        if (!value(name).empty()) body[name] = value(name);
    if (!value("index").empty()) body["index"] = std::stoi(value("index"));
    for (const auto* name : {"review", "day"})
        if (!value(name).empty()) body[name] = std::stoi(value(name));
    return body;
}

std::string requestAnonymousId(const crow::request& req, const nlohmann::json* body) {
    if (const char* value = req.url_params.get("anonymousId")) return value;
    if (body && body->is_object() && body->contains("anonymousId") && (*body)["anonymousId"].is_string()) {
        return (*body)["anonymousId"].get<std::string>();
    }
    const std::string cookies = req.get_header_value("Cookie");
    const std::string name = "gangyi_anonymous_id=";
    const auto start = cookies.find(name);
    if (start != std::string::npos) {
        const auto valueStart = start + name.size();
        const auto end = cookies.find(';', valueStart);
        return cookies.substr(valueStart, end == std::string::npos ? std::string::npos : end - valueStart);
    }
    const std::string referer = req.get_header_value("Referer");
    return queryValueFromUrl(referer, "anonymousId");
}

}  // namespace gangyi::http
