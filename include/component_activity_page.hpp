#pragma once

#include <nlohmann/json.hpp>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace gangyi {

inline constexpr std::size_t kComponentActivityPageBytes = 96000;

// 对已通过归属校验的保存记录分页。预算计量紧凑UTF8结果，不计外层模型请求和其它上下文。
inline nlohmann::json componentActivityPage(const nlohmann::json& activity, const std::string& interactionId,
                                           int offset, int limit) {
    using Json = nlohmann::json;
    if (offset < 0 || offset > 200 || limit < 1 || limit > 50) throw std::invalid_argument("轨迹分页超出范围");
    const auto& events = activity.at("events");
    if (!events.is_array() || events.size() > 200) throw std::invalid_argument("已保存的组件轨迹格式无效");
    Json result = Json::object();
    // 不复制后续不会返回的大型事件数组；其它轨迹元数据原样保留。
    for (const auto& field : activity.items()) if (field.key() != "events") result[field.key()] = field.value();
    result["events"] = Json::array(); result["interactionId"] = interactionId;
    result["paginationVersion"] = 2; result["offset"] = offset; result["requestedLimit"] = limit;
    result["storedEvents"] = events.size(); result["pageByteLimit"] = kComponentActivityPageBytes;
    result["encodedBytes"] = 0;
    Json selected = Json::array(); std::size_t eventBytes = 0;
    const auto measure = [&](std::size_t count, std::size_t bytes, bool byteLimited, bool oversized) {
        result["returnedEvents"] = count; result["nextOffset"] = static_cast<std::size_t>(offset) + count;
        result["hasMore"] = static_cast<std::size_t>(offset) + count < events.size();
        result["pageTruncatedByBytes"] = byteLimited; result["oversizedEvent"] = oversized;
        // 只序列化小型元数据；事件逐个计量一次。encodedBytes的位数变化也必须计入。
        result["encodedBytes"] = 0;
        for (int iteration = 0; iteration < 4; ++iteration) {
            const auto size = result.dump().size() + bytes + (count ? count - 1 : 0);
            if (result.at("encodedBytes") == size) return size;
            result["encodedBytes"] = size;
        }
        return result.at("encodedBytes").get<std::size_t>();
    };
    bool byteLimited = false, oversized = false;
    for (std::size_t index = static_cast<std::size_t>(offset); index < events.size() && selected.size() < static_cast<std::size_t>(limit); ++index) {
        const auto size = events[index].dump().size();
        const auto projected = measure(selected.size() + 1, eventBytes + size, false, false);
        if (projected > kComponentActivityPageBytes && !selected.empty()) { byteLimited = true; break; }
        selected.push_back(events[index]); eventBytes += size;
        if (projected > kComponentActivityPageBytes) {
            // 不能切断一个完整事件或停在原游标；超大单项明确标记，游标仍前进。
            oversized = true;
            byteLimited = index + 1 < events.size() && selected.size() < static_cast<std::size_t>(limit);
            break;
        }
    }
    measure(selected.size(), eventBytes, byteLimited, oversized);
    result["events"] = std::move(selected);
    return result;
}

} // namespace gangyi
