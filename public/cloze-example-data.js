/* 自编句子及公开词库，不包含标准答案；参考链接只用于连词讨论。 */
(function(root,factory){const data=factory();if(typeof module==='object'&&module.exports)module.exports=data;else root.GangyiClozeExample=data;})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const data=
/* GY_CLOZE_JSON_BEGIN */
{
  "schemaVersion": 1,
  "id": "cloze-connectors-20261204-v1",
  "fragments": [
    "I stayed home ",
    " it was raining, ",
    " I finished my reading."
  ],
  "options": [
    {
      "id": "because",
      "text": "because"
    },
    {
      "id": "and",
      "text": "and"
    },
    {
      "id": "but",
      "text": "but"
    },
    {
      "id": "although",
      "text": "although"
    }
  ],
  "sourceLabel": "自编连词讨论",
  "sourceUrl": null,
  "referenceUrl": "https://learnenglishteens.britishcouncil.org/grammar/a1-a2-grammar/conjunctions-or-so-because-although"
}
/* GY_CLOZE_JSON_END */
  ;
  function freeze(value){if(value&&typeof value==='object'){Object.values(value).forEach(freeze);Object.freeze(value);}return value;}
  return freeze(data);
});
