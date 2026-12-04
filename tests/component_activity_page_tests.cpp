#include "component_activity_page.hpp"
#include <cassert>
#include <iostream>

using Json = nlohmann::json;
using gangyi::componentActivityPage;

static void measured(const Json& page) {
    assert(page.at("encodedBytes").get<std::size_t>() == page.dump().size());
    if (!page.at("oversizedEvent").get<bool>())
        assert(page.dump().size() <= gangyi::kComponentActivityPageBytes);
}

int main() {
    Json activity = {{"componentId","long-source"},{"scoringEligible",false},
        {"sourceLabel",u8"自编协议材料"},{"events",Json::array()}};
    for (int index = 0; index < 60; ++index)
        activity["events"].push_back({{"seq",index + 701},{"text",u8"中文\"\\🙂"}});
    const auto original = activity;
    const auto first = componentActivityPage(activity,"input",0,50);
    measured(first);
    assert(first.at("events").size() == 50 && first.at("nextOffset") == 50 && first.at("hasMore") == true);
    assert(first.at("pageTruncatedByBytes") == false && first.at("paginationVersion") == 2);
    const auto last = componentActivityPage(activity,"input",50,50);
    measured(last);
    assert(last.at("events").size() == 10 && last.at("nextOffset") == 60 && last.at("hasMore") == false);
    for (int offset : {60,200}) {
        const auto page = componentActivityPage(activity,"input",offset,50); measured(page);
        assert(page.at("events").empty() && page.at("nextOffset") == offset && page.at("hasMore") == false);
    }
    assert(activity == original);

    // 大页逐页遍历；游标使用位置而非已截断历史中的全局seq，不丢失或重复事件。
    for (auto& event : activity["events"]) event["text"] = std::string(36000,'x') + u8"\"\\🙂中文";
    Json collected = Json::array(); int offset = 0; int pages = 0;
    do {
        const auto page = componentActivityPage(activity,u8"输入\"🙂",offset,50); measured(page);
        assert(page.at("scoringEligible") == false && page.at("sourceLabel") == activity.at("sourceLabel"));
        assert(!page.at("events").empty() && page.at("events").size() <= 2);
        for (const auto& event : page.at("events")) collected.push_back(event);
        assert(page.at("nextOffset").get<int>() > offset);
        offset = page.at("nextOffset").get<int>(); ++pages;
        if (!page.at("hasMore").get<bool>()) break;
        assert(page.at("pageTruncatedByBytes") == true && pages < 100);
    } while (true);
    assert(collected == activity.at("events") && offset == 60);

    // 单条超预算仍返回完整记录并前进；不能拆事件或陷在同一个游标。
    activity["events"][0]["text"] = std::string(110000,'q');
    for (int limit : {1,50}) {
        const auto page = componentActivityPage(activity,"input",0,limit);
        assert(page.at("encodedBytes").get<std::size_t>() == page.dump().size());
        assert(page.at("oversizedEvent") == true && page.at("events").size() == 1 && page.at("nextOffset") == 1);
        assert(page.at("events")[0] == activity.at("events")[0]);
        assert(page.at("pageTruncatedByBytes") == (limit > 1));
    }
    activity["events"] = Json::array(); measured(componentActivityPage(activity,"input",0,1));
    const auto rejects = [&](int badOffset,int badLimit) {
        bool rejected = false;
        try { (void)componentActivityPage(activity,"input",badOffset,badLimit); }
        catch (const std::exception&) { rejected = true; }
        assert(rejected);
    };
    rejects(-1,1); rejects(201,1); rejects(0,0); rejects(0,51);
    activity["events"] = Json::object(); rejects(0,1);
    activity["events"] = Json::array();
    for (int index=0;index<201;++index) activity["events"].push_back(index);
    rejects(0,1);
    std::cout << "活动页字节预算、连续游标及完整事件检查通过\n";
}
