/* 自编排版与事实记录；标记内JSON是浏览器和C++共同使用的唯一资料。 */
(function(root,factory){const value=factory();if(typeof module==='object'&&module.exports)module.exports=value;else root.GangyiLewisMolecules=value;})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const data=
/* GY_LEWIS_JSON_BEGIN */
{"schemaVersion":1,"id":"lewis-molecules-20261204-v1","sourceUrls":["https://openstax.org/books/chemistry-2e/pages/7-3-lewis-symbols-and-structures","https://openstax.org/books/chemistry-2e/pages/7-4-formal-charges-and-resonance"],"valenceElectrons":{"H":1,"C":4,"N":5,"O":6},"molecules":[
{"id":"h2","formula":"H₂","name":"氢气","atoms":[["H",140,140],["H",260,140]],"bonds":[[0,1]],"bondOrders":[1],"lonePairs":[0,0]},
{"id":"n2","formula":"N₂","name":"氮气","atoms":[["N",140,140],["N",260,140]],"bonds":[[0,1]],"bondOrders":[3],"lonePairs":[1,1]},
{"id":"o2","formula":"O₂","name":"氧气","atoms":[["O",140,140],["O",260,140]],"bonds":[[0,1]],"bondOrders":[2],"lonePairs":[2,2]},
{"id":"h2o","formula":"H₂O","name":"水","atoms":[["O",200,100],["H",90,210],["H",310,210]],"bonds":[[0,1],[0,2]],"bondOrders":[1,1],"lonePairs":[2,0,0]},
{"id":"nh3","formula":"NH₃","name":"氨","atoms":[["N",200,140],["H",70,140],["H",330,140],["H",200,250]],"bonds":[[0,1],[0,2],[0,3]],"bondOrders":[1,1,1],"lonePairs":[1,0,0,0]},
{"id":"ch4","formula":"CH₄","name":"甲烷","atoms":[["C",200,140],["H",200,30],["H",70,140],["H",330,140],["H",200,250]],"bonds":[[0,1],[0,2],[0,3],[0,4]],"bondOrders":[1,1,1,1],"lonePairs":[0,0,0,0,0]},
{"id":"co2","formula":"CO₂","name":"二氧化碳","atoms":[["C",200,140],["O",70,140],["O",330,140]],"bonds":[[0,1],[0,2]],"bondOrders":[2,2],"lonePairs":[0,2,2]}
]}
/* GY_LEWIS_JSON_END */
  ;
  function freeze(value){if(value&&typeof value==='object'){Object.values(value).forEach(freeze);Object.freeze(value);}return value;}
  return freeze(data);
});
