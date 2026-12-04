#include "interactive_map.hpp"
#include <cassert>
#include <iostream>
#include <random>

using Json = nlohmann::json;
int main() {
    const auto config=gangyi::checkedMapConfig({{"type","map_lab"}});
    Json state={{"schemaVersion",1},{"contentVersion",2},{"selectedId","a"},{"comparisonId","b"},{"probeLatitude",0},{"probeLongitude",0}};
    auto value=gangyi::checkedMapObservation(config,state,2);
    const double pi=std::acos(-1.0);
    assert(std::abs(value.at("comparisonDistanceKm").get<double>()-pi*6371/2)<1e-8);
    assert(value.at("dataKind")=="illustrative_not_observed" && value.at("selectedPoint").at("sourceUrl").is_null());
    assert(value.at("scoringEligible")==false && value.at("probeToSelectedKm")==0);
    const auto distance=[](double a,double b,double c,double d){return gangyi::mapCentralAngle(a,b,c,d)*6371;};
    assert(std::abs(distance(0,179,0,-179)-pi*6371/90)<1e-8);
    assert(distance(0,-180,0,180)<1e-8);
    assert(distance(90,-100,90,80)<1e-8);
    assert(std::abs(distance(0,0,0,180)-pi*6371)<1e-8);
    assert(std::isfinite(distance(0,0,0.000000001,179.999999999)));
    std::mt19937 random(20261204);std::uniform_real_distribution<double> lat(-90,90),lon(-180,180);
    for(int i=0;i<1000;++i){
        const double a=lat(random),b=lon(random),c=lat(random),d=lon(random),e=lat(random),f=lon(random);
        const double ab=distance(a,b,c,d),ba=distance(c,d,a,b),ac=distance(a,b,e,f),bc=distance(c,d,e,f);
        assert(std::isfinite(ab) && ab>=0 && ab<=pi*6371+1e-8);
        assert(std::abs(ab-ba)<1e-8 && ac<=ab+bc+1e-8);
    }
    Json course={{"type","map_lab"},{"datasetId","course_locations"},{"points",Json::array({
        {{"id","east"},{"label","协议点甲（非实测）"},{"latitude",0},{"longitude",179},{"sourceUrl","https://example.org/source-a"},{"timeLabel","课程所给时期"}},
        {{"id","west"},{"label","协议点乙（非实测）"},{"latitude",0},{"longitude",-179},{"sourceUrl","https://example.org/source-b"}}})}};
    state["selectedId"]="east";state["comparisonId"]="west";state["probeLongitude"]=180;
    value=gangyi::checkedMapObservation(course,state,2);
    assert(value.at("longitudeSeparationDeg")==2 && value.at("dataKind")=="course_provided_not_verified");
    assert(value.at("selectedPoint").at("timeLabel")=="课程所给时期");
    const auto rejected=[](auto call){bool failed=false;try{call();}catch(const std::exception&){failed=true;}assert(failed);};
    for(const auto& patch:Json::array({Json{{"points",course.at("points")}},Json{{"sphereRadiusKm",1}},Json{{"score",100}},
        Json{{"comparisonDistanceKm",1}},Json{{"probeLatitude",true}},Json{{"probeLatitude",91}},Json{{"selectedId","missing"}},Json{{"contentVersion",1}}})){
        auto bad=state;bad.update(patch);rejected([&]{gangyi::checkedMapObservation(course,bad,2);});
    }
    auto bad=course;bad["points"][1]["id"]="east";rejected([&]{gangyi::checkedMapConfig(bad);});
    bad=course;bad["points"][1]["sourceUrl"]="javascript:alert(1)";rejected([&]{gangyi::checkedMapConfig(bad);});
    bad=course;bad["points"][1]["longitude"]=181;rejected([&]{gangyi::checkedMapConfig(bad);});
    bad=course;bad["points"][1]["population"]=100;rejected([&]{gangyi::checkedMapConfig(bad);});
    bad=course;bad["datasetId"]="illustrative_coordinates";rejected([&]{gangyi::checkedMapConfig(bad);});
    std::cout<<"地图球面距离、反经线/球极/对跖点、1000组对称/三角不等式与固定资料拒绝通过\n";
}
