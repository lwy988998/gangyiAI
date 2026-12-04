/* 依据教材核对后自编的正常成年人双循环流程；未复制教材图片或解剖位置。 */
(function(root,factory){const data=factory();if(typeof module==='object'&&module.exports)module.exports=data;else root.GangyiCirculationData=data;})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const data=
/* GY_CIRCULATION_JSON_BEGIN */
{
  "schemaVersion": 1,
  "id": "human-double-circulation-20261204-v1",
  "model": "normal_adult_double_circulation_schematic",
  "sourceUrls": [
    "https://openstax.org/books/anatomy-and-physiology-2e/pages/19-1-heart-anatomy",
    "https://openstax.org/books/anatomy-and-physiology-2e/pages/20-1-structure-and-function-of-blood-vessels",
    "https://openstax.org/books/anatomy-and-physiology-2e/pages/20-5-circulatory-pathways"
  ],
  "nodes": [
    {
      "id": "right_atrium",
      "label": "右心房",
      "kind": "atrium",
      "region": "heart_right",
      "relativeOxygen": "lower",
      "direction": null,
      "note": "接收体静脉回流，再将血液送入右心室。",
      "nextId": "right_ventricle"
    },
    {
      "id": "right_ventricle",
      "label": "右心室",
      "kind": "ventricle",
      "region": "heart_right",
      "relativeOxygen": "lower",
      "direction": null,
      "note": "将血液经肺动脉送往肺部。",
      "nextId": "pulmonary_artery"
    },
    {
      "id": "pulmonary_artery",
      "label": "肺动脉",
      "kind": "artery",
      "region": "pulmonary",
      "relativeOxygen": "lower",
      "direction": "away_from_heart",
      "note": "离开心脏去往肺部；属于动脉，但血液含氧相对较低。",
      "nextId": "lung_capillaries"
    },
    {
      "id": "lung_capillaries",
      "label": "肺毛细血管",
      "kind": "capillary",
      "region": "pulmonary",
      "relativeOxygen": "increasing",
      "direction": null,
      "note": "正常气体交换时，氧进入血液，二氧化碳由血液进入肺泡。",
      "nextId": "pulmonary_vein"
    },
    {
      "id": "pulmonary_vein",
      "label": "肺静脉",
      "kind": "vein",
      "region": "pulmonary",
      "relativeOxygen": "higher",
      "direction": "toward_heart",
      "note": "从肺部返回左心房；属于静脉，但血液含氧相对较高。",
      "nextId": "left_atrium"
    },
    {
      "id": "left_atrium",
      "label": "左心房",
      "kind": "atrium",
      "region": "heart_left",
      "relativeOxygen": "higher",
      "direction": null,
      "note": "接收肺静脉回流，再将血液送入左心室。",
      "nextId": "left_ventricle"
    },
    {
      "id": "left_ventricle",
      "label": "左心室",
      "kind": "ventricle",
      "region": "heart_left",
      "relativeOxygen": "higher",
      "direction": null,
      "note": "将血液经主动脉及体动脉分支送往全身组织。",
      "nextId": "systemic_artery"
    },
    {
      "id": "systemic_artery",
      "label": "体动脉（含主动脉与分支）",
      "kind": "artery",
      "region": "systemic",
      "relativeOxygen": "higher",
      "direction": "away_from_heart",
      "note": "离开心脏，把血液送往组织毛细血管。",
      "nextId": "tissue_capillaries"
    },
    {
      "id": "tissue_capillaries",
      "label": "组织毛细血管",
      "kind": "capillary",
      "region": "systemic",
      "relativeOxygen": "decreasing",
      "direction": null,
      "note": "在此简化正常模型中，向组织输送氧并接收组织产生的二氧化碳。",
      "nextId": "systemic_vein"
    },
    {
      "id": "systemic_vein",
      "label": "体静脉回流",
      "kind": "vein",
      "region": "systemic",
      "relativeOxygen": "lower",
      "direction": "toward_heart",
      "note": "血液经体静脉回流，最终返回右心房。",
      "nextId": "right_atrium"
    }
  ]
}
/* GY_CIRCULATION_JSON_END */
  ;
  function freeze(value){if(value&&typeof value==='object'){Object.values(value).forEach(freeze);Object.freeze(value);}return value;}
  return freeze(data);
});
