#include "interactive_circulation.hpp"
#include <cassert>
#include <iostream>
#include <vector>

using Json = nlohmann::json;
int main() {
    const Json config = {{"type", "circulation_lab"}};
    const auto checked = gangyi::checkedCirculationConfig(config);
    assert(checked.at("datasetId") == "human-double-circulation-20261204-v1");
    const std::vector<std::string> order = {"right_atrium", "right_ventricle", "pulmonary_artery", "lung_capillaries", "pulmonary_vein",
        "left_atrium", "left_ventricle", "systemic_artery", "tissue_capillaries", "systemic_vein"};
    const std::vector<std::string> vessels = {"pulmonary_artery", "pulmonary_vein", "systemic_artery", "systemic_vein"};
    Json state = {{"schemaVersion", 1}, {"contentVersion", 7}, {"step", 0}, {"selectedVesselId", "pulmonary_artery"}, {"comparisonVesselId", "pulmonary_vein"}};
    for (int step = 0; step <= 20; ++step) {
        state["step"] = step;
        const auto result = gangyi::checkedCirculationObservation(config, state, 7);
        assert(result.at("currentNode").at("id") == order.at(static_cast<std::size_t>(step % 10)));
        assert(result.at("nextNode").at("id") == order.at(static_cast<std::size_t>((step + 1) % 10)));
        assert(result.at("completedSchematicLoops") == step / 10);
        assert(result.at("walkedEdges").size() == static_cast<std::size_t>(step));
        assert(result.at("bloodOxygenPercent").is_null() && result.at("elapsedPhysiologicalSeconds").is_null());
        assert(result.at("scoringEligible") == false && result.at("oxygenationDefinesVesselKind") == false);
        for (int edge = 0; edge < step; ++edge) {
            assert(result.at("walkedEdges").at(edge).at("from") == order.at(static_cast<std::size_t>(edge % 10)));
            assert(result.at("walkedEdges").at(edge).at("to") == order.at(static_cast<std::size_t>((edge + 1) % 10)));
        }
        for (const auto& a : vessels) for (const auto& b : vessels) {
            auto comparison = state; comparison["selectedVesselId"] = a; comparison["comparisonVesselId"] = b;
            const auto observed = gangyi::checkedCirculationObservation(config, comparison, 7);
            assert(observed.at("sameVesselKind") == observed.at("sameFlowDirection"));
            const auto selected = observed.at("selectedVessel");
            assert(selected.at("direction") == (selected.at("kind") == "artery" ? "away_from_heart" : "toward_heart"));
        }
    }
    assert(gangyi::circulationNode("pulmonary_artery").at("relativeOxygen") == "lower");
    assert(gangyi::circulationNode("pulmonary_vein").at("relativeOxygen") == "higher");
    assert(gangyi::circulationNode("systemic_artery").at("relativeOxygen") == "higher");
    assert(gangyi::circulationNode("systemic_vein").at("relativeOxygen") == "lower");
    assert(gangyi::circulationNode("lung_capillaries").at("relativeOxygen") == "increasing");
    assert(gangyi::circulationNode("tissue_capillaries").at("relativeOxygen") == "decreasing");
    for (const auto& patch : Json::array({Json{{"step", -1}}, Json{{"step", 21}}, Json{{"step", true}}, Json{{"step", 1.5}},
        Json{{"nodes", Json::array()}}, Json{{"score", 100}}, Json{{"bloodOxygenPercent", 98}}, Json{{"elapsedPhysiologicalSeconds", 10}},
        Json{{"contentVersion", 8}}, Json{{"selectedVesselId", "left_atrium"}}, Json{{"comparisonVesselId", "unknown"}}})) {
        auto forged = state; forged.update(patch); bool denied = false;
        try { gangyi::checkedCirculationObservation(config, forged, 7); } catch (...) { denied = true; }
        assert(denied);
    }
    bool denied = false;
    try { gangyi::checkedCirculationConfig({{"type", "circulation_lab"}, {"datasetId", "fetal_model"}}); } catch (...) { denied = true; }
    assert(denied);
    std::cout << "双循环21步重放、16类血管配对、含氧与流向区分及固定资料拒绝通过\n";
}
