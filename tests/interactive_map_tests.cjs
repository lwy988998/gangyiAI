// 距离对称、球极/反经线与固定资料保护；不冒充真实地理教学效果。
const test=require('node:test'),assert=require('node:assert/strict');
const maps=require('../public/interactive-map.js');
const base={type:'map_lab'},state={schemaVersion:1,contentVersion:1,selectedId:'a',comparisonId:'b',probeLatitude:0,probeLongitude:0};
const config=(a,b)=>({type:'map_lab',datasetId:'course_locations',points:[
  {id:'a',label:'示例A',latitude:a[0],longitude:a[1],sourceUrl:'https://example.org/a'},
  {id:'b',label:'示例B',latitude:b[0],longitude:b[1],sourceUrl:'https://example.org/b',timeLabel:'材料时期'}]});
test('重合、反经线、球极和对跖点按球面模型计算',()=>{
  const defaultResult=maps.calculate(base,state,1);assert.ok(Math.abs(defaultResult.comparisonDistanceKm-Math.PI*6371/2)<1e-8);
  assert.equal(defaultResult.selectedPoint.sourceUrl,null);assert.equal(defaultResult.scoringEligible,false);
  for(const [a,b,angle]of [[[0,179],[0,-179],2],[[0,-180],[0,180],0],[[90,0],[90,150],0],[[0,0],[0,180],180],[[0,0],[0,179.9999999],179.9999999]]){
    const result=maps.calculate(config(a,b),state,1);assert.ok(Math.abs(result.comparisonCentralAngleDeg-angle)<1e-7);
  }
});
test('随机三角不等式与对称性，结果有限且不超过半周长',()=>{
  let seed=20261204;const random=()=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/2**32;};
  const point=()=>[random()*180-90,random()*360-180],distance=(a,b)=>maps.calculate(config(a,b),state,1).comparisonDistanceKm;
  for(let i=0;i<1000;i++){const a=point(),b=point(),c=point(),ab=distance(a,b);assert.ok(Number.isFinite(ab)&&ab>=0&&ab<=Math.PI*6371+1e-8);assert.ok(Math.abs(ab-distance(b,a))<1e-8);assert.ok(ab<=distance(a,c)+distance(c,b)+1e-8);}
});
test('课程资料和结果不可由状态改写，副本不影响原配置',()=>{
  const original=config([10,179],[20,-179]),checked=maps.validate(original);checked.points[0].label='修改副本';assert.equal(original.points[0].label,'示例A');
  for(const patch of [{points:original.points},{sphereRadiusKm:1},{comparisonDistanceKm:0},{score:100},{probeLatitude:true},{probeLongitude:181},{contentVersion:2},{selectedId:'missing'}])assert.throws(()=>maps.calculate(original,{...state,...patch},1));
  for(const value of [{type:'map_lab',datasetId:'population'},config([91,0],[0,0]),{...original,points:[original.points[0],original.points[0]]},{...original,points:original.points.map(p=>({...p,sourceUrl:'javascript:alert(1)'}))},{type:'map_lab',points:original.points}])assert.throws(()=>maps.validate(value));
});
test('反经线绘图必须断开，不跨整图连接概略海岸段',()=>{
  const path=maps.coastlinePath([[[179,10],[-179,11],[-178,12]]]);assert.equal((path.match(/M/g)||[]).length,2);assert.equal((path.match(/L/g)||[]).length,1);
});
