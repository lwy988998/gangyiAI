#ifdef NDEBUG
#undef NDEBUG
#endif
#include "interactive_capabilities.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    using Json = nlohmann::json;
    // 同一生产入口也提供跨语言差分驱动，不启动模型或服务。
    if (argc == 2 && std::string(argv[1]) == "--observe") {
        std::string line;
        while (std::getline(std::cin, line)) {
            try { const auto input = Json::parse(line); std::cout << gangyi::checkedLabObservation(input.at("config"), input.at("state"), input.at("version")).dump() << '\n'; }
            catch (const std::exception&) { std::cout << "{\"rejected\":true}\n"; }
        }
        return 0;
    }
    assert(argc == 2);
    std::ifstream file(argv[1]); Json programs; file >> programs;
    for (const auto& config : programs) {
        const auto canonical = gangyi::checkedLabConfig(config); assert(canonical == config);
        Json values = Json::object(); for (const auto& item : config.at("variables")) values[item.at("id").get<std::string>()] = item.at("initial");
        Json state = {{"schemaVersion",1},{"contentVersion",7},{"values",values}};
        const auto observed = gangyi::checkedLabObservation(config, state, 7);
        assert(observed.at("evaluationStatus") == "ready" && observed.at("resultSource") == "interpreted_ai_rules" && observed.at("scoringEligible") == false);
        for (const auto& patch : Json::array({Json{{"score",100}},Json{{"contentVersion",6}},Json{{"schemaVersion",true}},Json{{"values",{{"unexpected",1}}}}})) {
            auto bad = state; bad.update(patch); bool denied = false;
            try { gangyi::checkedLabObservation(config,bad,7); } catch (const std::exception&) { denied = true; } assert(denied);
        }
    }
    auto bad = programs[0]; bad["derived"][0]["expr"] = Json::array({"fetch","https://example.com"});
    bool denied = false; try { gangyi::checkedLabConfig(bad); } catch (const std::exception&) { denied = true; } assert(denied);
    bad = programs[0]; bad["derived"][0]["expr"] = "acceleration";
    denied = false; try { gangyi::checkedLabConfig(bad); } catch (const std::exception&) { denied = true; } assert(denied);
    bool found = false;
    const auto capabilities = gangyi::interactiveCapabilities();
    for (const auto& item : capabilities.at("components")) if (item.at("type") == "generated_lab") {
        found = true; assert(!item.contains("example") && item.contains("protocol"));
    }
    assert(found);
    std::cout << "新互动程序、条件短路、输入保护与能力协议检查通过\n";
}
