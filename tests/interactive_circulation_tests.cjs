// 教材固定路线和方向/含氧区分的回归；步进不转化为时间或成绩。
const test=require('node:test'),assert=require('node:assert/strict');
const lab=require('../public/interactive-circulation.js'),data=require('../public/circulation-data.js');
const config={type:'circulation_lab'},state={schemaVersion:1,contentVersion:1,step:0,selectedVesselId:'pulmonary_artery',comparisonVesselId:'pulmonary_vein'};
test('21步按教材路线闭环重放，展示步数没有生理时长和血氧值',()=>{
  const order=['right_atrium','right_ventricle','pulmonary_artery','lung_capillaries','pulmonary_vein','left_atrium','left_ventricle','systemic_artery','tissue_capillaries','systemic_vein'];
  assert.deepEqual(data.nodes.map(n=>n.id),order);assert.equal(new Set(order).size,10);
  for(let step=0;step<=20;step++){
    const value=lab.calculate(config,{...state,step},1);assert.equal(value.currentNode.id,order[step%10]);assert.equal(value.nextNode.id,order[(step+1)%10]);
    assert.equal(value.completedSchematicLoops,Math.floor(step/10));assert.equal(value.walkedEdges.length,step);
    value.walkedEdges.forEach((edge,i)=>assert.deepEqual(edge,{from:order[i%10],to:order[(i+1)%10]}));
    assert.equal(value.bloodOxygenPercent,null);assert.equal(value.elapsedPhysiologicalSeconds,null);assert.equal(value.scoringEligible,false);
  }
});
test('16类血管配对按相对心脏流向区分类别，含氧不是分类依据',()=>{
  const facts={pulmonary_artery:['artery','away_from_heart','lower'],pulmonary_vein:['vein','toward_heart','higher'],systemic_artery:['artery','away_from_heart','higher'],systemic_vein:['vein','toward_heart','lower']};
  for(const [a,expected]of Object.entries(facts))for(const b of Object.keys(facts)){
    const value=lab.calculate(config,{...state,selectedVesselId:a,comparisonVesselId:b},1),part=value.selectedVessel;
    assert.deepEqual([part.kind,part.direction,part.relativeOxygen],expected);assert.equal(value.sameVesselKind,value.sameFlowDirection);assert.equal(value.oxygenationDefinesVesselKind,false);
  }
  assert.equal(lab.calculate(config,{...state,step:3},1).currentNode.relativeOxygen,'increasing');
  assert.equal(lab.calculate(config,{...state,step:8},1).currentNode.relativeOxygen,'decreasing');
});
test('固定资料、伪造结果、陈旧版本和非法步数被拒绝，回执不共享可变事实',()=>{
  for(const patch of [{step:-1},{step:21},{step:true},{step:1.5},{nodes:[]},{score:100},{bloodOxygenPercent:98},{elapsedPhysiologicalSeconds:10},{contentVersion:2},{selectedVesselId:'left_atrium'},{comparisonVesselId:'unknown'}])assert.throws(()=>lab.calculate(config,{...state,...patch},1));
  for(const patch of [{datasetId:'fetal_model'},{schemaVersion:true},{step:'1'}])assert.throws(()=>lab.validate({...config,...patch}));
  const observed=lab.calculate(config,state,1);observed.currentNode.label='修改副本';observed.sourceUrls.push('https://example.invalid');
  assert.equal(lab.calculate(config,state,1).currentNode.label,'右心房');assert.equal(data.sourceUrls.length,3);
});
