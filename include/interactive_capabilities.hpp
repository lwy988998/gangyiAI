#pragma once

#include "interactive_sets.hpp"
#include "interactive_labs.hpp"

namespace gangyi {

// 从生产校验器取得默认配置，能力说明明确列出限制，避免把注册名称当作无限能力。
inline nlohmann::json interactiveCapabilities() {
    using Json = nlohmann::json;
    const Json descriptors = Json::array({
        {{"type","sets"},{"subject","数学"},{"purpose","有限集合交并补、子集、真子集与相等"},
         {"limits",{{"members",16},{"labelUtf8Bytes",64},{"operations",setOperations()}}},
         {"example",{{"universe",{"1","2","3"}},{"setA",{"1","2"}},{"setB",{"2","3"}},{"operation","relations"}}}},
        {{"type","function_lab"},{"subject","数学"},{"purpose","常数、一次、二次多项式系数、定义域、值域和零点探索"},
         {"limits",{{"coefficientMin",-10},{"coefficientMax",10},{"coefficientStep",0.5},{"viewportMin",-20},{"viewportMax",20},
            {"domain",{{"default","real"},{"optional","closed_interval"},{"min",-20},{"max",20}}},{"arbitraryExpressionSupported",false}}}},
        {{"type","wave_lab"},{"subject","物理"},{"purpose","向右传播的理想简谐横波、波长周期与固定质点振动"},
         {"limits",{{"amplitudeM",{0,2}},{"waveSpeedMps",{1,5}},{"periodSeconds",{1,4}},
            {"timeSeconds",{0,8}},{"probeXM",{0,12}},{"parameterSteps",{{"amplitudeM",0.5},{"waveSpeedMps",1},{"periodSeconds",0.5},{"timeSeconds",0.25},{"probeXM",0.5}}},
            {"wavelength","waveSpeedMps * periodSeconds"},{"playback","手动播放，暂停保存，不逐帧触发AI"},
            {"reflectionInterferenceEnergy",false}}}},
        {{"type","triangle_lab"},{"subject","数学"},{"purpose","平面三角形顶点、边长、角度和面积探索"},
         {"limits",{{"dimensions",2},{"vertexCount",3},{"coordinateRange",{-10,10}},{"coordinateStep",0.5},
            {"degenerate","顶点共线或重合时面积为零，不判断边角类型"},{"exactEquilateral",false},
            {"equilateralLimit","半整数坐标网格无法精确构造非退化等边三角形"},{"spatialGeometry",false},{"arbitraryConstruction",false}}}},
        {{"type","statistics_lab"},{"subject","数学"},{"purpose","有限单变量数据的平均数、中位数、众数及两种方差"},
         {"limits",{{"items",{1,32}},{"valueRange",{-100,100}},{"step",0.5},{"varianceBasis",{"population","sample"}},
            {"sampleVarianceMinimumCount",2},{"allUniqueModes","此处记无众数"},{"populationInference",false}}}},
        {{"type","equation_lab"},{"subject","数学"},{"purpose","一元一次方程的同解变形与精确分数"},
         {"limits",{{"sideFormat","left/right:[一次项系数,常数]"},{"integerCoefficients",{-20,20}},
            {"operations",{"add_x","add_constant","multiply","divide"}},{"integerOperand",{-10,10}},
            {"maxSteps",12},{"nonzeroScaleRequired",true},{"rationalNumeratorDenominatorMax",1000000},
            {"nonlinearEquations",false},{"inequalities",false}}}},
        {{"type","vector_lab"},{"subject","数学"},{"purpose","平面向量加减、实数倍、长度、数量积与夹角"},
         {"limits",{{"dimensions",2},{"coordinateRange",{-10,10}},{"scalarRange",{-3,3}},{"step",0.5},
            {"operations",{"add","subtract","scale_a"}},{"zeroVectorDirection","零向量的方向、夹角及方向关系不作判断"},
            {"spatialVectors",false}}}},
        {{"type","number_line"},{"subject","数学"},{"purpose","区间开闭、射线、空集、单点集与观察点归属"},
         {"limits",{{"numericRange",{-20,20}},{"step",0.5},{"unboundedEndpoint","lower为null表示负无穷，upper为null表示正无穷；无穷端不能闭合"},
            {"stateFields",{"lower","upper","lowerClosed","upperClosed","point"}},{"multipleIntervals",false}}}},
        {{"type","circuit_lab"},{"subject","物理"},{"purpose","理想两电阻串联或并联"},
         {"limits",{{"modes",{"series","parallel"}},{"voltageV",{1,24}},{"resistanceOhm",{1,100}},{"integerOnly",true}}}},
        {{"type","motion_lab"},{"subject","物理"},{"purpose","一维恒定加速度下的位置、位移、路程、速度与速率"},
         {"limits",{{"initialPositionM",{-100,100}},{"initialVelocityMps",{-20,20}},
            {"accelerationMps2",{-10,10}},{"timeSeconds",{0,20}},{"variableAcceleration",false}}}},
        {{"type","periodic_lab"},{"subject","化学"},{"purpose","118种元素选择、周期与族比较、中性原子组成及前20号电子层示意"},
         {"limits",{{"datasetId",kPeriodicElementsId},{"atomicNumber",{1,118}},{"selectionFields",{"selectedZ","comparisonZ"}},
            {"highlight",{"none","period","group"}},{"neutralShellDiagramThroughAtomicNumber",20},
            {"seriesGroup","镧系及锕系单列，group为null，不作统一同族判断"},
            {"neutrons","缺少具体同位素，保持未知"},{"ionsIsotopesBondsReactionPrediction",false}}}},
        {{"type","chemical_balance"},{"subject","化学"},{"purpose","已注册反应的原子守恒配平"},
         {"limits",{{"reactionIds",{"water","methane","iron_oxide"}},{"coefficients",{1,8}},{"arbitraryReactionSupported",false}}}},
        {{"type","cell_lab"},{"subject","生物"},{"purpose","典型真核植物/动物细胞结构功能比较"},
         {"limits",{{"cellTypes",{"plant","animal"}},{"allOrganellesSupported",false},{"toScale",false}}}},
        {{"type","energy_lab"},{"subject","物理"},{"purpose","恒定重力与给定非保守功下的机械能预算、动能和速率比较"},
         {"limits",{{"massKg",{0.01,10000}},{"gravityMps2",{0.1,50}},{"heightM",{-1000,1000}},
           {"initialSpeedMps",{0,1000}},{"nonConservativeWorkJ",{-1000000,1000000}},
           {"units","kg、m、m/s、m/s²、J"},{"potential","只计恒定重力势能，不含弹簧"},
           {"energyFeasible","只是能量必要条件，不保证路线、方向或时间；不足时动能和速率为null"},
           {"negativeWorkIsAllHeat",false},{"measurementOrMastery",false},{"trajectoryRotationCollision",false}}}},
        {{"type","lewis_lab"},{"subject","化学"},{"purpose","七种注册中性分子的共享电子对、孤电子对和形式电荷记账探索"},
         {"limits",{{"moleculeIds",{"h2","n2","o2","h2o","nh3","ch4","co2"}},{"datasetId",kLewisMoleculesId},
           {"sharedPairsPerConnection",{0,3}},{"lonePairsPerAtom",{0,4}},{"atomsAndConnections","按注册分子固定，零共享对只是记账尝试"},
           {"shellTargets","H为2，当前C/N/O为8；不是所有化学物质的普遍判据"},
           {"formalCharge","均分成键电子的记账量，不是实际电荷或氧化数"},
           {"consistentDoesNotProve","唯一结构、稳定性、真实存在、空间构型、极性或掌握"},
           {"ionsRadicalsResonanceOrbitalReactionPrediction",false}}}},
        {{"type","cloze_lab"},{"subject","英语"},{"purpose","绑定本课原文的共享词库、逐空候选或自由填写与理由讨论"},
         {"limits",{{"datasetIds",{kClozeExampleId,"course_cloze"}},{"modes",{"word_bank","multiple_choice","free_text"}},{"fragments",{2,21}},{"fragmentUtf8Bytes",800},{"totalFragmentUtf8Bytes",16000},
           {"wordBankOptions",{2,24}},{"multipleChoiceOptionsPerGap",{2,6}},{"optionUtf8Bytes",120},{"reasonUtf8BytesPerGap",480},
           {"allowReuse","仅共享词库使用，false时每项最多使用一次"},{"choiceScope","逐空模式以空位索引和本组选项标识共同定位"},{"recentSummaryByteLimit",32000},
           {"freeTextUtf8BytesPerGap",120},{"freeText","course_cloze固定原文，单行原字保留；choices保存文字而非候选标识，enteredText绑定空位；空白不计已填"},
           {"answersInPublicConfig",false},{"automaticCorrectnessOrScore",false},{"automaticInflectionOrListeningEvaluation",false}}}},
        {{"type","circulation_lab"},{"subject","生物"},{"purpose","正常成年人简化双循环的心房心室、肺部与组织路线和动静脉比较"},
         {"limits",{{"datasetId",kCirculationId},{"step",{0,20}},{"vesselIds",{"pulmonary_artery","pulmonary_vein","systemic_artery","systemic_vein"}},
           {"classificationBasis","相对心脏的血流方向，不是含氧高低"},{"schematic","正常成年人闭环，省略瓣膜和支路，非解剖比例图"},
           {"elapsedTimeOxygenPercentBloodPressureOrDiagnosis",false},{"fetalOrPathologicalShunts",false},{"explorationScored",false}}}},
        {{"type","map_lab"},{"subject","地理"},{"purpose","固定来源地点的经纬度、短经度角与球面最短弧距离探索"},
         {"limits",{{"datasetIds",{"illustrative_coordinates","course_locations"}},{"coursePoints",{2,12}},
           {"pointFields",{"id","label","latitude","longitude","sourceUrl","timeLabel"}},{"latitude",{-90,90}},{"longitude",{-180,180}},
           {"sphereRadiusKm",6371},{"coastlineDataset","natural-earth-5.1.2-coastline-110m"},
           {"projection","等距圆柱示意，投影长度不是球面距离"},{"sourceVerified",false},
           {"pole","经度不唯一，反经线180°与−180°为同一经线"},{"routeTerrainPopulationResourcePrediction",false}}}},
        {{"type","ecology_lab"},{"subject","生物"},{"purpose","单链营养级生产能量与逐级假设效率比较"},
         {"limits",{{"levels",{2,5}},{"producerEnergy",{0,1000000}},{"energyUnit","kJ/(m²·年)"},
           {"transferPercents","levels减一项，0至100整数；极端值仅作计算边界"},{"dataKind","illustrative_not_observed"},
           {"efficiencyIsUniversalLaw",false},{"allDifferenceIsHeat",false},{"foodWebOrPopulationPrediction",false},{"explorationScored",false}}}},
        {{"type","history_lab"},{"subject","历史"},{"purpose","课程有来源事件的时间排序，兼容Apollo11演示"},
          {"limits",{{"datasetIds",{"apollo11","course_events"}},{"eventCount",{2,12}},
             {"courseEventFields",{"id","label","date","sourceUrl"}},{"dateFormat","YYYY-MM-DD或YYYY；公元前年份写-YYYY，不设零年，年份绝对值1至9999"},
             {"sourceUrl","HTTPS公开来源链接，不自动核验内容"},{"courseFactsVerified",false},
             {"sameDayOrdering","同日并列；年份精度重叠时chronology为uncertain、chronological为空"},
             {"bceYearSupported",true},{"approximateDatesOrDateRangesSupported",false},{"causalityOrMasteryScored",false}}}},
        {{"type","climate_lab"},{"subject","地理"},{"purpose","自编教学数据的月气温/降水比较"},
          {"limits",{{"datasetIds",{"illustrative_north","course_station"}},{"months",{1,12}},
             {"courseStationFields",{"stationName","year","sourceUrl","temperaturesC","precipitationMm"}},
             {"monthlySeriesLength",12},{"missingValue","null，不当作零或插值"},{"year","公元1至9999，单一年度"},
             {"temperatureRangeC",{-100,100}},{"precipitationRangeMm",{0,20000}},{"stationFactsAutoVerified",false},
             {"climateNormalOrClassificationSupported",false}}}},
        {{"type","annotation_lab"},{"subject","语文"},{"purpose","本课原文片段阅读标注"},
         {"limits",{{"fragmentCount",{2,16}},{"fragmentUtf8Bytes",240},{"totalUtf8Bytes",2400},{"markCodes",{0,1,2,3}},
            {"selectionMode",{{"maxSelections",16},{"reasonUtf8Bytes",480},{"offsetUnit","Unicode code points"},{"range","start含端点，end不含端点，按拼接后的原文索引"}}},{"uniqueAnswer",false}}},
         {"example",{{"fragments",{"本课已有的第一段原文。","本课已有的第二段原文。"}}}}},
        {{"type","sentence_lab"},{"subject","英语"},{"purpose","本课真实句子片段成分标注"},
         {"limits",{{"fragmentCount",{2,16}},{"fragmentUtf8Bytes",240},{"totalUtf8Bytes",2400},{"roleCodes",{0,1,2,3,4}},{"audioSupported",false}}},
         {"example",{{"fragments",{"The students","read books."}}}}},
        {{"type","algorithm_lab"},{"subject","计算机"},{"purpose","升序冒泡排序与有序数组二分查找步进"},
         {"limits",{{"algorithms",{"bubble_sort","binary_search"}},{"length",{2,8}},{"integerValues",{0,99}},
            {"binarySearch",{{"sortedRequired",true},{"target",{0,99}},{"duplicates","返回本次命中索引，不保证首个"}}},{"arbitraryExecution",false}}}}
    });
    Json result = Json::array();
    for (auto item : descriptors) {
        const auto type = item.at("type").get<std::string>();
        auto example = item.value("example", Json::object()); example["type"] = type;
        if (type == "sets") {
            item["example"] = checkedSetConfig(example); item["example"]["type"] = "sets";
            item["checkedExercise"] = {{"tool", "append_section"}, {"field", "section.question.setExercise"}, {"schemaVersion", 1},
                {"description", u8"单选题从全集和子集生成题面及私有答案。提供 config 或同课已保存的 mediaId。运算题提供2至6个候选集合，关系题由程序生成互斥选项。探索仍不评分。"}};
        } else item["example"] = checkedLabConfig(example);
        if (type == "cloze_lab") {
            const auto& material = clozeExample(); const auto& options = material.at("options");
            item["multipleChoiceExample"] = checkedClozeConfig({{"type", "cloze_lab"}, {"datasetId", "course_cloze"},
                {"mode", "multiple_choice"}, {"sourceLabel", "自编连词讨论（逐空独立候选示例）"}, {"fragments", material.at("fragments")},
                {"gapOptions", Json::array({Json::array({options.at(0), options.at(1), options.at(2)}),
                                           Json::array({options.at(1), options.at(2), options.at(3)})})}});
            item["freeTextExample"] = checkedClozeConfig({{"type","cloze_lab"},{"datasetId","course_cloze"},
                {"mode","free_text"},{"sourceLabel","自编连词讨论（自由填写示例）"},{"fragments",material.at("fragments")}});
        }
        item["schemaVersion"] = 1;
        item["activityReading"] = {{"default","componentActivities摘要"},{"detailsTool","read_component_activity"},{"pageLimit",50},
            {"paginationVersion",2},{"pageByteLimit",96000},{"cursor","nextOffset：保留事件的位置，不是seq"},
            {"oversizedEvent","单项超预算时完整返回该项，游标仍前进"}};
        item["scoringEligible"] = false;
        item["recovery"] = "按课时、组件、内容版本保存合法状态；版本变化时不声称完整恢复";
        result.push_back(std::move(item));
    }
    return {{"schemaVersion",1},{"revision","2026-12-04-cloze-free-text-v3"},{"components",result},
        {"unsupportedBehavior","使用文字回退并说明限制，不生成或执行任意组件代码"}};
}

}
