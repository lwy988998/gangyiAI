/* 同一生成程序在前后端的差分与恶意/错误输入边界；不调用模型。 */
'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {spawnSync}=require('node:child_process');
const api=require('../public/generated-interaction.js');
const labs=require('../public/interactive-labs.js');
const programs=require('./fixtures/generated_interaction_programs.json');
const state=(config,version=7)=>api.checkedState(api.validate(config),null,version);
const writtenAnswer=' 先预测：角度增大。\n符号 < >  🙂 ';
const writtenProgram={...programs[1],textInputs:[{id:'prediction',label:'写下你的预测'},{id:'observation',label:'你观察到了什么？'}]};
const discreteInvalid=[
  config=>config.variables[0].options=['相同','相同','第三项'],
  config=>config.variables[0].options=['仅一项'],
  config=>config.variables[0].options[0]='文'.repeat(54),
  config=>config.variables[0].initial=0.5,
  config=>config.variables[0].min=-1,
  config=>config.variables[0].step=0.5,
  config=>config.variables[1].max=2,
  config=>config.variables[1].options=['关闭','打开'],
  config=>config.scene[2]={kind:'circle',x:'scenario',y:160,r:10,drag:{x:'scenario'}},
  config=>config.scene[0].when=['fetch',1],
  config=>config.scene[0].when='missing',
  config=>config.scene[0].when=Array.from({length:18}).reduce(expr=>['sin',expr],1),
];
test('通用入口、条件短路和服务端来源标记',()=>{
  assert(labs.types.includes('generated_lab'));
  for(const config of programs){
    const result=labs.calculate(config,state(config),7);
    assert.equal(result.evaluationStatus,'ready');
    assert.equal(result.resultSource,'interpreted_ai_rules');
    assert.equal(result.scoringEligible,false);
  }
  assert.equal(api.observe(programs[1],state(programs[1]),7).derived.value,0);
});
test('拒绝宿主指令、漏检字段、深度越界、循环引用及伪造结果',()=>{
  const reject=edit=>{const config=structuredClone(programs[0]);edit(config);assert.throws(()=>api.validate(config));};
  reject(config=>config.script='fetch("/")');
  reject(config=>config.expectedResponses=['答案']);
  reject(config=>config.derived[0].expr=['fetch',1]);
  reject(config=>config.derived[0].expr=[['sin'],1]);
  reject(config=>config.derived[0].expr='acceleration');
  reject(config=>{config.derived[0].expr=Array.from({length:18}).reduce(expr=>['sin',expr],1);});
  reject(config=>config.variables[0].id='__proto__');
  reject(config=>config.scene.push({kind:'polygon',points:[[0,0],[1,1],[2,0]],x:['fetch',1]}));
  for(const patch of [{score:100},{contentVersion:8},{schemaVersion:true},{values:{angle:0.2,gravity:true,position:200}}]){
    assert.throws(()=>api.observe(programs[0],{...state(programs[0]),...patch},7));
  }
});
test('生成规则运行出错仍保留真实输入，恢复有效参数后可继续',()=>{
  const config=structuredClone(programs[1]);config.derived[0].expr=['sqrt','u'];
  const input=state(config);input.values.u=-1;
  const result=api.observe(config,input,7);
  assert.equal(result.evaluationStatus,'error');assert.equal(result.values.u,-1);
  assert.deepEqual(result.derived,{});assert.deepEqual(result.readouts,[]);
  input.values.u=4;assert.equal(api.observe(config,input,7).derived.value,2);
});
test('离散控件的状态、来源标签和条件绘图不混入客户端结论',()=>{
  const config=api.validate(programs[2]),input=state(config);
  let result=api.execute(config,input);
  assert.equal(result.scene[0],null);assert.equal(result.scene[1],null);assert.equal(result.scene[2].drag.x,'px');
  assert.deepEqual(result.result.selectionLabels,{scenario:'第一情境'});
  input.values.scenario=1;input.values.guide=1;
  result=api.execute(config,input);assert(result.scene[0]&&result.scene[1]);assert.equal(result.result.derived.value,440);
  const guarded=structuredClone(config);guarded.scene[0].x=['/',1,'guide'];
  input.values.guide=0;assert.equal(api.observe(guarded,input,7).evaluationStatus,'ready');
  guarded.scene[0].when=1;assert.equal(api.observe(guarded,input,7).evaluationStatus,'error');
  for(const edit of discreteInvalid){const bad=structuredClone(config);edit(bad);assert.throws(()=>api.validate(bad));}
  for(const values of [{scenario:.5},{scenario:3},{guide:.5},{guide:true}]){
    assert.throws(()=>api.observe(config,{...input,values:{...input.values,...values}},7));
  }
  assert.throws(()=>api.observe(config,{...input,selectionLabels:{scenario:'伪造'}},7));
});
test('自由回答保留原字与换行，独立于计算、按钮及正式评价',()=>{
  const initial=state(writtenProgram);
  assert.deepEqual(initial.textValues,{prediction:'',observation:''});
  initial.textValues.prediction=writtenAnswer;
  const observed=labs.calculate(writtenProgram,initial,7);
  assert.deepEqual(observed.studentText.prediction,{label:'写下你的预测',text:writtenAnswer});
  assert.equal(observed.derived.value,labs.calculate(programs[1],state(programs[1]),7).derived.value);
  assert.equal(observed.scoringEligible,false);
  assert.throws(()=>api.observe(writtenProgram,{...initial,textValues:{prediction:writtenAnswer}},7));
  assert.throws(()=>api.observe(programs[1],initial,7));
  for(const value of ['文'.repeat(161),'\u0000','\uD800',42]){
    assert.throws(()=>api.observe(writtenProgram,{...initial,textValues:{...initial.textValues,prediction:value}},7));
  }
  for(const update of [
    config=>config.derived[0].expr='prediction',
    config=>config.actions[0].set.prediction=0,
    config=>config.textInputs[0].id='u',
    config=>config.textInputs[0].initial='模型代写',
  ]){
    const invalid=structuredClone(writtenProgram);update(invalid);assert.throws(()=>api.validate(invalid));
  }
});
test('C++与浏览器解释器对相同输入逐项一致', {skip:!process.env.GANGYI_GENERATED_DRIVER},()=>{
  const inputs=[];
  for(const config of programs)for(let i=0;i<50;i++){
    const input=state(config);
    config.variables.forEach((variable,index)=>input.values[variable.id]=['select','toggle'].includes(variable.control)?i%(variable.max+1):variable.min+(variable.max-variable.min)*((i*17+index*11)%51)/50);
    inputs.push({config,state:input,version:7});
  }
  const broken=structuredClone(programs[1]);broken.derived[0].expr=['sqrt','u'];
  inputs.push({config:broken,state:{...state(broken),values:{u:-1,px:300,py:160}},version:7});
  for(const modify of [config=>config.script='alert(1)',config=>config.derived[0].expr=['fetch',1],config=>config.derived[0].expr='acceleration']){
    const config=structuredClone(programs[0]);modify(config);inputs.push({config,state:state(programs[0]),version:7});
  }
  for(const modify of discreteInvalid){const config=structuredClone(programs[2]);modify(config);inputs.push({config,state:state(programs[2]),version:7});}
  for(const patch of [{values:{scenario:.5,guide:0,px:220}},{values:{scenario:3,guide:0,px:220}},{values:{scenario:1,guide:.5,px:220}},{values:{scenario:1,guide:true,px:220}},{selectionLabels:{scenario:'伪造'}}]){
    inputs.push({config:programs[2],state:{...state(programs[2]),...patch},version:7});
  }
  for(const when of [0,1]){const config=structuredClone(programs[2]);config.scene[0].x=['/',1,'guide'];config.scene[0].when=when;inputs.push({config,state:state(config),version:7});}
  for(const prediction of ['',writtenAnswer,'文'.repeat(160),'文'.repeat(161),'\u000B','\uD800',null]){
    inputs.push({config:writtenProgram,state:{...state(writtenProgram),textValues:{prediction,observation:'原始观察'}},version:7});
  }
  const textOnly={...writtenProgram,variables:[],derived:[],readouts:[],actions:[],scene:[]};
  inputs.push({config:textOnly,state:state(textOnly),version:7});
  inputs.push({config:writtenProgram,state:state(programs[1]),version:7});
  inputs.push({config:writtenProgram,state:{...state(writtenProgram),studentText:{prediction:{label:'伪造题目',text:'伪造回答'}}},version:7});
  const run=spawnSync(process.env.GANGYI_GENERATED_DRIVER,['--observe'],{input:inputs.map(input=>JSON.stringify(input)).join('\n')+'\n',encoding:'utf8',maxBuffer:4e6});
  assert.equal(run.status,0,run.stderr);
  const results=run.stdout.trim().split(/\r?\n/).map(line=>JSON.parse(line));assert.equal(results.length,inputs.length);
  function compare(left,right){
    if(typeof left==='number'){assert.equal(typeof right,'number');assert(Math.abs(left-right)<=1e-9*Math.max(1,Math.abs(left)));return;}
    if(left&&typeof left==='object'){assert.deepEqual(Object.keys(left).sort(),Object.keys(right).sort());for(const key of Object.keys(left))compare(left[key],right[key]);return;}
    assert.equal(left,right);
  }
  inputs.forEach((input,index)=>{
    let result;try{result=api.observe(input.config,input.state,input.version);}catch{result={rejected:true};}
    // 人类可读错误文字可以不同；错误状态与保留输入必须一致。
    if(result.error&&results[index].error){delete result.error;delete results[index].error;}
    compare(result,results[index]);
  });
});
