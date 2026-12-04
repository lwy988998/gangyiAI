/* 正常成年人双循环的简化路线；展示步数不代表真实时间、血氧值或成绩。 */
(function(root,factory){
  const data=typeof module==='object'&&module.exports?require('./circulation-data.js'):root.GangyiCirculationData;
  const api=factory(data);if(typeof module==='object'&&module.exports)module.exports=api;else root.GangyiInteractiveCirculation=api;
})(typeof globalThis==='object'?globalThis:this,function(data){
  'use strict';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  function integer(value,min,max){if(typeof value!=='number'||!Number.isInteger(value)||value<min||value>max)throw new Error('循环步数和版本须为范围内整数。');return value;}
  function nodeById(id){const value=data.nodes.find(node=>node.id===id);if(!value)throw new Error('循环结构未注册。');return value;}
  function vesselId(value){const node=typeof value==='string'&&nodeById(value);if(!node||!['artery','vein'].includes(node.kind))throw new Error('比较只接受本模型注册的四类动静脉。');return value;}
  function validate(source){
    if(!source||Array.isArray(source)||source.type!=='circulation_lab'||own(source,'schemaVersion',1)!==1||own(source,'datasetId',data.id)!==data.id)throw new Error('循环组件类型或资料版本无效。');
    return {type:'circulation_lab',schemaVersion:1,datasetId:data.id,step:integer(own(source,'step',0),0,20),
      selectedVesselId:vesselId(own(source,'selectedVesselId','pulmonary_artery')),comparisonVesselId:vesselId(own(source,'comparisonVesselId','pulmonary_vein'))};
  }
  function checkedState(source,state,version){
    validate(source);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==5||state.schemaVersion!==1||state.contentVersion!==version||
      !['step','selectedVesselId','comparisonVesselId'].every(key=>Object.hasOwn(state,key)))throw new Error('循环状态已过期或含固定路线、结果或分数。');
    return {schemaVersion:1,contentVersion:version,step:integer(state.step,0,20),selectedVesselId:vesselId(state.selectedVesselId),comparisonVesselId:vesselId(state.comparisonVesselId)};
  }
  function calculate(source,input,version){
    const state=checkedState(source,input,version),current=data.nodes[state.step%10],selected=nodeById(state.selectedVesselId),comparison=nodeById(state.comparisonVesselId);
    return {...state,datasetId:data.id,currentNode:{...current},nextNode:{...nodeById(current.nextId)},completedSchematicLoops:Math.floor(state.step/10),withinLoopStep:state.step%10,
      walkedEdges:Array.from({length:state.step},(_,i)=>({from:data.nodes[i%10].id,to:data.nodes[(i+1)%10].id})),selectedVessel:{...selected},comparisonVessel:{...comparison},
      sameVesselKind:selected.kind===comparison.kind,sameFlowDirection:selected.direction===comparison.direction,sameRelativeOxygen:selected.relativeOxygen===comparison.relativeOxygen,
      vesselKindBasis:'flow_direction_relative_to_heart',oxygenationDefinesVesselKind:false,model:data.model,sourceUrls:[...data.sourceUrls],bloodOxygenPercent:null,
      elapsedPhysiologicalSeconds:null,kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:'program_lookup_and_path_replay',dataKind:'textbook_based_schematic_not_measurement'};
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion;
    const initial=()=>({schemaVersion:1,contentVersion:version,step:config.step,selectedVesselId:config.selectedVesselId,comparisonVesselId:config.comparisonVesselId});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController();
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const oxygen={lower:'含氧相对较低',higher:'含氧相对较高',increasing:'肺部气体交换，含氧由较低转为较高',decreasing:'与组织交换，含氧由较高转为较低'};
    const direction={away_from_heart:'离开心脏',toward_heart:'返回心脏'},kind={artery:'动脉',vein:'静脉'};
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='circulation_lab';
    frame.append(node('p','沿路线走过心房、心室、肺部与组织，再比较肺动脉和肺静脉：血管名称由流向决定，还是由含氧高低决定？','il-instruction'));
    const controls=node('div','','il-lab-actions'),previous=node('button','上一步','dc-button'),next=node('button','下一步','dc-button');previous.type=next.type='button';
    const position=node('span','','il-note');position.style.margin='0';controls.append(previous,next,position);frame.append(controls);
    const layout=node('div','','il-circulation-layout'),process=node('ol','','il-circulation-route');process.setAttribute('aria-label','正常成年人双循环简化流向');
    const items=data.nodes.map(part=>{const item=node('li',part.label);item.dataset.circulationNode=part.id;process.append(item);return item;});
    const detail=node('div'),result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');const note=node('p','','il-note');note.setAttribute('role','status');
    const functionText=node('p'),nextText=node('p','','il-note');detail.append(result,functionText,nextText);layout.append(process,detail);frame.append(layout);
    const comparisons=node('div','','il-lab-controls'),selects=[];
    function select(label,key){
      const row=node('label',label,'il-lab-control'),field=node('select');field.setAttribute('aria-label',label);
      for(const part of data.nodes.filter(part=>['artery','vein'].includes(part.kind))){const option=node('option',part.label);option.value=part.id;field.append(option);}
      listen(field,'change',()=>{state[key]=field.value;changed();});row.append(field);comparisons.append(row);selects.push(()=>{field.value=state[key];});
    }
    select('比较血管A','selectedVesselId');select('比较血管B','comparisonVesselId');frame.append(comparisons);
    const table=node('table','','il-atom-table');table.append(node('caption','按流向和相对含氧情况分别比较'));
    const head=node('tr');head.append(node('th','比较项'),node('th','A'),node('th','B'));const body=node('tbody');table.append(head,body);
    const cells=[];for(const label of ['血管','类别','相对心脏的流向','相对含氧情况']){const row=node('tr'),a=node('td'),b=node('td');row.append(node('th',label),a,b);body.append(row);cells.push([a,b]);}
    const wrap=node('div');wrap.style.overflowX='auto';wrap.append(table);frame.append(wrap,
      node('p','肺动脉把血液送离心脏，肺静脉把血液送回心脏。此模型中二者的相对含氧情况与常见体动脉、体静脉相反，不能按含氧高低给动静脉命名。','il-note'),
      node('p','这是正常成年人双循环的简化流向示意，非解剖位置或比例图。省略瓣膜、微小血管、冠脉及门脉等支路；不表示这些结构不存在。不适用于胎儿或病理分流。不计算血流时间、血压、血氧百分比或诊断。步数与回到起点次数只描述本图操作，不对应心动周期，探索不计成绩。','il-note'));
    const sources=node('p','','il-note');data.sourceUrls.forEach((url,index)=>{if(index)sources.append(doc.createTextNode(' · '));const link=node('a',['心脏与双循环依据','血管分类依据','循环路线依据'][index]);link.href=url;link.target='_blank';link.rel='noopener noreferrer';sources.append(link);});frame.append(sources,note);
    note.textContent=invalid?'旧草稿不符合当前版本，已按本课配置重新开始。':restored?'已恢复上次观察。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';actions.append(reset);
    function changed(kind='change'){update();options.onChange?.(checkedState(config,state,version),{kind});}
    listen(previous,'click',()=>{if(state.step>0){state.step--;changed();}});listen(next,'click',()=>{if(state.step<20){state.step++;changed();}});
    listen(reset,'click',()=>{state=initial();note.textContent='已恢复本课初始观察。';changed('reset');});
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释请求未完成，可以稍后重试。';}finally{explain.disabled=false;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    function update(){
      const observed=calculate(config,state,version);previous.disabled=state.step===0;next.disabled=state.step===20;selects.forEach(bind=>bind());
      position.textContent=`示意步数 ${state.step}/20 · 回到起点 ${observed.completedSchematicLoops} 次`;
      items.forEach((item,index)=>{const current=index===observed.withinLoopStep;item.classList.toggle('is-current',current);if(current)item.setAttribute('aria-current','step');else item.removeAttribute('aria-current');});
      const text=`当前：${observed.currentNode.label}，${oxygen[observed.currentNode.relativeOxygen]}。`;if(result.textContent!==text)result.textContent=text;
      functionText.textContent=observed.currentNode.note;nextText.textContent=`沿正常路线，下一结构为${observed.nextNode.label}。`;
      [observed.selectedVessel,observed.comparisonVessel].forEach((part,index)=>{[part.label,kind[part.kind],direction[part.direction],oxygen[part.relativeOxygen]].forEach((value,row)=>{cells[row][index].textContent=value;});});
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
