#include "interactive_cloze.hpp"
#include "component_activity.hpp"
#include <cassert>
#include <iostream>
#include <vector>

using Json = nlohmann::json;
int main() {
    const Json config = {{"type", "cloze_lab"}};
    const Json empty = {{"schemaVersion", 1}, {"contentVersion", 3}, {"choices", {nullptr, nullptr}}, {"reasons", {"", ""}}, {"focusedGap", 0}};
    auto result = gangyi::checkedClozeObservation(config, empty, 3);
    assert(result.at("filledCount") == 0 && result.at("allFilled") == false && result.at("correctness").is_null());
    assert(result.at("passageWithChoices") == "I stayed home [未选择] it was raining, [未选择] I finished my reading.");
    const std::vector<Json> values = {nullptr, "because", "and", "but", "although"};
    int accepted = 0;
    for (const auto& a : values) for (const auto& b : values) for (bool reuse : {false, true}) {
        auto source = config; source["allowReuse"] = reuse;
        auto state = empty; state["choices"] = {a, b}; state["reasons"] = {"解释一", "解释二"};
        if (!reuse && !a.is_null() && a == b) {
            bool denied = false; try { gangyi::checkedClozeObservation(source, state, 3); } catch (...) { denied = true; } assert(denied);
            continue;
        }
        result = gangyi::checkedClozeObservation(source, state, 3);
        const int count = (a.is_null() ? 0 : 1) + (b.is_null() ? 0 : 1);
        assert(result.at("filledCount") == count && result.at("allFilled") == (count == 2));
        assert(result.at("correctness").is_null() && result.at("scoringEligible") == false);
        assert(result.at("gaps").at(0).at("optionId") == a && result.at("gaps").at(1).at("optionId") == b);
        assert(result.at("gaps").at(1).at("reason") == "解释二");
        ++accepted;
    }
    assert(accepted == 46);
    const Json course = {{"type", "cloze_lab"}, {"datasetId", "course_cloze"}, {"sourceLabel", "上传材料片段（协议示例）"},
        {"fragments", {"  Café 🌱\n", " <b>原文</b> ", "。"}}, {"options", {{{"id", "a"}, {"text", "first"}}, {{"id", "b"}, {"text", "then"}}}}};
    auto state = empty; state["choices"] = {"a", "b"}; state["focusedGap"] = 1;
    result = gangyi::checkedClozeObservation(course, state, 3);
    assert(result.at("passageWithChoices") == "  Café 🌱\nfirst <b>原文</b> then。");
    assert(result.at("dataKind") == "course_provided_text_not_verified" && result.at("referenceUrl").is_null());
    assert(result.at("sourceFragments") == course.at("fragments"));
    auto utf8 = empty; std::string maximum; for (int i = 0; i < 120; ++i) maximum += "🌱";
    utf8["reasons"][0] = maximum; gangyi::checkedClozeObservation(config, utf8, 3);
    utf8["reasons"][0] = maximum + "🌱";
    bool denied = false; try { gangyi::checkedClozeObservation(config, utf8, 3); } catch (...) { denied = true; } assert(denied);
    for (const auto& patch : Json::array({Json{{"fragments", {"换原文"}}}, Json{{"options", Json::array()}}, Json{{"score", 100}},
        Json{{"correctness", true}}, Json{{"choices", {"unknown", nullptr}}}, Json{{"choices", {true, nullptr}}},
        Json{{"reasons", {"只有一项"}}}, Json{{"focusedGap", 2}}, Json{{"contentVersion", 4}}})) {
        auto forged = empty; forged.update(patch); denied = false;
        try { gangyi::checkedClozeObservation(config, forged, 3); } catch (...) { denied = true; } assert(denied);
    }
    for (const auto* key : {"answer", "answers", "correctAnswer", "correctAnswers", "solution", "solutions", "score", "expectedChoices", "correctOptionIds", "assessmentCriteria"}) {
        auto forbidden = course; forbidden[key] = nullptr; denied = false;
        try { gangyi::checkedClozeConfig(forbidden); } catch (...) { denied = true; } assert(denied);
    }
    for (const auto& patch : Json::array({Json{{"fragments", {"", ""}}}, Json{{"sourceLabel", ""}}, Json{{"sourceUrl", "javascript:alert(1)"}},
        Json{{"sourceUrl", "https://example.org/\n"}}, Json{{"allowReuse", "true"}}, Json{{"fragments", {"a", "b", "c", "d"}}},
        Json{{"options", {{{"id", "a"}, {"text", "x"}}, {{"id", "a"}, {"text", "y"}}}}},
        Json{{"options", {{{"id", "a"}, {"text", "x"}}, {{"id", "b"}, {"text", "x"}}}}}})) {
        auto bad = course; bad.update(patch); denied = false;
        try { gangyi::checkedClozeConfig(bad); } catch (...) { denied = true; } assert(denied);
    }
    // 摘要不在每个历史快照重复原文，理由仍可从同一事件状态及首末观察读取；原始完整记录不变。
    Json trace = {{"events", Json::array()}, {"scoringEligible", false}};
    auto fullState = empty; fullState["choices"] = {"because", "and"}; fullState["reasons"] = {std::string(400, 'r'), std::string(400, 's')};
    for (int index = 0; index < 20; ++index) trace["events"].push_back({{"seq", index + 1}, {"kind", "change"}, {"state", fullState},
        {"observation", gangyi::checkedClozeObservation(config, fullState, 3)}});
    const Json activities = {{"cloze-example", trace}};
    const auto before = activities.dump();
    const auto summary = gangyi::componentActivitySummaries(activities).at("cloze-example");
    assert(summary.at("recentEvents").at(0).at("state").at("reasons") == fullState.at("reasons"));
    assert(summary.at("lastObserved").at("reasons") == fullState.at("reasons"));
    assert(!summary.at("recentEvents").at(0).at("observation").contains("sourceFragments"));
    assert(summary.at("lastObserved").at("summaryProjection") == "cloze_bound_fields_v2");
    assert(summary.at("observationProjection").at("fullDetailsTool") == "read_component_activity");
    assert(summary.at("lastObserved").at("correctness").is_null());
    assert(activities.dump() == before && activities.at("cloze-example").at("events").at(0).at("observation").contains("sourceFragments"));
    assert(summary.dump().size() < activities.dump().size());
    const Json ordinary = {{"resultSource", "program_calculation"}, {"sourceFragments", {"普通组件保留"}}};
    assert(gangyi::componentObservationSummary(ordinary, true) == ordinary);
    const Json mc = {{"type", "cloze_lab"}, {"datasetId", "course_cloze"}, {"mode", "multiple_choice"},
        {"sourceLabel", "自编逐空选项（协议示例）"}, {"fragments", {"A ", " B ", " C"}},
        {"gapOptions", {{{{"id", "a"}, {"text", "before"}}, {{"id", "b"}, {"text", "while"}}},
                        {{{"id", "a"}, {"text", "Then"}}, {{"id", "c"}, {"text", "Instead"}}}}}};
    auto sameIds = empty; sameIds["choices"] = {"a", "a"};
    const auto independent = gangyi::checkedClozeObservation(mc, sameIds, 3);
    assert(independent.at("gaps").at(0).at("selectedText") == "before");
    assert(independent.at("gaps").at(1).at("selectedText") == "Then");
    assert(independent.at("allFilled") == true && independent.at("correctness").is_null());
    assert(!independent.contains("wordBank") && !independent.contains("allowReuse"));
    const auto canonical = gangyi::checkedClozeConfig(mc);
    assert(gangyi::checkedClozeConfig(canonical) == canonical);
    for (const auto& patch : Json::array({Json{{"mode", "unknown"}}, Json{{"options", Json::array()}},
            Json{{"allowReuse", false}}, Json{{"gapOptions", {mc.at("gapOptions").at(0)}}}})) {
        auto bad = mc; bad.update(patch); denied = false;
        try { gangyi::checkedClozeConfig(bad); } catch (...) { denied = true; } assert(denied);
    }
    auto wrongScope = sameIds; wrongScope["choices"] = {"a", "b"}; denied = false;
    try { gangyi::checkedClozeObservation(mc, wrongScope, 3); } catch (...) { denied = true; } assert(denied);
    auto longConfig = mc; longConfig["fragments"] = Json::array({std::string(800, 'p')});
    longConfig["gapOptions"] = Json::array();
    auto longState = empty; longState["choices"] = Json::array(); longState["reasons"] = Json::array();
    for (int index = 0; index < 20; ++index) {
        longConfig["fragments"].push_back(std::string(760, 'q'));
        longConfig["gapOptions"].push_back({{{"id", "a"}, {"text", "word" + std::to_string(index)}},
                                             {{"id", "b"}, {"text", "choice" + std::to_string(index)}}});
        longState["choices"].push_back("a"); longState["reasons"].push_back(std::string(480, 'r'));
    }
    longState["focusedGap"] = 19;
    const auto longObserved = gangyi::checkedClozeObservation(longConfig, longState, 3);
    assert(longObserved.at("gapCount") == 20 && longObserved.at("gaps").at(19).at("selectedText") == "word19");
    auto excessive = longConfig; excessive["fragments"][1] = std::string(761, 'q'); denied = false;
    try { gangyi::checkedClozeConfig(excessive); } catch (...) { denied = true; } assert(denied);
    excessive = longConfig; excessive["fragments"].push_back("x"); denied = false;
    try { gangyi::checkedClozeConfig(excessive); } catch (...) { denied = true; } assert(denied);
    Json largeTrace = {{"events", Json::array()}, {"scoringEligible", false}};
    for (int index = 0; index < 6; ++index) largeTrace["events"].push_back({{"seq", index + 1}, {"kind", "change"},
        {"state", longState}, {"observation", longObserved}});
    Json largeActivities = {{"long-cloze", largeTrace}}; const auto originalLarge = largeActivities.dump();
    const auto compact = gangyi::componentActivitySummaries(largeActivities).at("long-cloze");
    assert(compact.at("recentEvents").dump().size() <= 32000 && compact.at("summaryTruncated") == true);
    assert(compact.at("recentEvents").back().at("seq") == 6 && compact.at("recentEvents").front().at("seq") > 1);
    assert(compact.at("lastObserved").at("reasons") == longState.at("reasons"));
    assert(!compact.at("lastObserved").contains("gapOptions") && largeActivities.dump() == originalLarge);
    // JSON转义会增加字节数；即使理由和选项大量含引号，也按实际编码大小限制摘要。
    auto escapedConfig = longConfig, escapedState = longState;
    escapedConfig["sourceLabel"] = std::string(240, '"');
    const std::string prefix = "https://example.org/?q=";
    escapedConfig["sourceUrl"] = prefix + std::string(2048 - prefix.size(), '"');
    for (int index = 0; index < 20; ++index) {
        escapedConfig["gapOptions"][index] = {{{"id", std::string(48, 'a')}, {"text", std::string(119, '"') + "x"}},
                                             {{"id", std::string(48, 'b')}, {"text", "other"}}};
        escapedState["choices"][index] = std::string(48, 'a'); escapedState["reasons"][index] = std::string(480, '"');
    }
    const auto escapedObserved = gangyi::checkedClozeObservation(escapedConfig, escapedState, 3);
    Json escapedTrace = {{"events", Json::array()}};
    for (int index = 0; index < 3; ++index) escapedTrace["events"].push_back({{"seq", index + 1}, {"kind", "change"},
        {"state", escapedState}, {"observation", escapedObserved}});
    const auto escapedSummary = gangyi::componentActivitySummaries(Json{{"escaped", escapedTrace}}).at("escaped");
    assert(escapedSummary.at("recentEvents").dump().size() <= 32000);
    assert(!escapedSummary.at("recentEvents").back().at("observation").contains("sourceUrl"));
    assert(escapedSummary.at("lastObserved").at("reasons") == escapedState.at("reasons"));
    {
        auto freeSource = course; freeSource.erase("options"); freeSource["mode"]="free_text";
        auto input = empty; input["choices"]={" Has been ",u8"don't 🌱"}; input["reasons"]={"保留学生原话","理由二"};
        const auto original=input;
        const auto observed=gangyi::checkedClozeObservation(freeSource,input,3);
        assert(input==original && observed.at("choices")==input.at("choices"));
        assert(observed.at("gaps")[0].at("enteredText")==" Has been " && observed.at("gaps")[1].at("reason")=="理由二");
        assert(observed.at("allFilled")==true && observed.at("correctness").is_null() && observed.at("scoringEligible")==false);
        assert(!observed.contains("wordBank") && !observed.contains("gapOptions") && !observed.at("gaps")[0].contains("optionId"));
        assert(observed.at("passageWithChoices")==u8"  Café 🌱\n Has been  <b>原文</b> don't 🌱。");
        assert(gangyi::checkedClozeConfig(gangyi::checkedClozeConfig(freeSource))==gangyi::checkedClozeConfig(freeSource));
        input["choices"]={nullptr,u8" \u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u202f\u205f\u3000"};
        const auto spaces=gangyi::checkedClozeObservation(freeSource,input,3);
        assert(spaces.at("filledCount")==0 && spaces.at("allFilled")==false && spaces.at("gaps")[1].at("enteredText")==input["choices"][1]);
        input["choices"]={"",nullptr};assert(gangyi::checkedClozeObservation(freeSource,input,3).at("filledCount")==0);
        std::string limit;for(int index=0;index<30;++index)limit+=u8"🌱";
        input["choices"]={limit,"<img src=x onerror=alert(1)>"};
        assert(gangyi::checkedClozeObservation(freeSource,input,3).at("gaps")[1].at("enteredText")==input.at("choices")[1]);
        for(const auto& bad:Json::array({limit+u8"🌱",std::string(121,'a'),"a\nb","a\tb","a\rb",u8"a\u0085b",u8"a\u2028b",u8"a\u2029b",true,42})){
            auto invalid=input;invalid["choices"][0]=bad;bool rejected=false;
            try{gangyi::checkedClozeObservation(freeSource,invalid,3);}catch(...){rejected=true;}assert(rejected);
        }
        for(const auto* key:{"options","gapOptions","allowReuse","expectedResponses","correctResponses","acceptedAnswers"}){
            auto invalid=freeSource;invalid[key]=nullptr;bool rejected=false;
            try{gangyi::checkedClozeConfig(invalid);}catch(...){rejected=true;}assert(rejected);
        }
        auto huge=freeSource;huge["fragments"]=Json::array();for(int index=0;index<21;++index)huge["fragments"].push_back(index==0?std::string(800,'p'):std::string(760,'q'));
        auto many=empty;many["choices"]=Json::array();many["reasons"]=Json::array();many["focusedGap"]=19;
        for(int index=0;index<20;++index){many["choices"].push_back(limit);many["reasons"].push_back(std::string(480,'r'));}
        assert(gangyi::checkedClozeObservation(huge,many,3).at("filledCount")==20);
        const Json record={{"events",{{{"seq",1},{"kind","change"},{"state",original},{"observation",observed}}}}};
        const auto saved=record.dump();
        const auto projected=gangyi::componentActivitySummaries(Json{{"free",record}}).at("free");
        assert(projected.at("lastObserved").at("gaps")[0].at("enteredText")==original.at("choices")[0]);
        assert(projected.at("recentEvents")[0].at("state").at("choices")==original.at("choices") && record.dump()==saved);
        assert(!projected.at("lastObserved").contains("sourceFragments") && projected.at("recentEventByteLimit")==32000);
        assert(projected.at("observationProjection").at("version")=="cloze_bound_fields_v3");
        Json largeRecord={{"events",Json::array()}};const auto largeObserved=gangyi::checkedClozeObservation(huge,many,3);
        for(int index=0;index<10;++index)largeRecord["events"].push_back({{"seq",index+1},{"kind","change"},{"state",many},{"observation",largeObserved}});
        const auto summary=gangyi::componentActivitySummaries(Json{{"free",largeRecord}}).at("free");
        assert(summary.at("recentEvents").dump().size()<=32000 && summary.at("summaryTruncated")==true);
        assert(summary.at("lastObserved").at("gaps")[19].at("enteredText")==limit);
        // 非完形摘要不得读取或解释其它组件的mode字段。
        const Json other={{"events",{{{"seq",1},{"kind","change"},{"state",Json::object()},
            {"observation",{{"resultSource","program_calculation"},{"mode",42}}}}}}};
        assert(gangyi::componentActivitySummaries(Json{{"other",other}}).at("other").at("lastObserved").at("mode")==42);
    }
    std::cout << "完形三模式、自由填写原字与空白、46种共享选择、20空及摘要限制通过\n";
}
