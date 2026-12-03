/* 受控单链能量比较；教学假设与程序计算不作为实测或成绩。 */
(function(root,factory){
  const api=factory();
  if(typeof module==='object'&&module.exports)module.exports=api;
  else root.GangyiInteractiveEcology=api;
})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  const names=['生产者','初级消费者','次级消费者','三级消费者','四级消费者'];
  function integer(value,min,max){
    if(!Number.isSafeInteger(value)||value<min||value>max)throw new Error('生态模型参数须为范围内整数。');
    return value;
  }
  function validate(source){
    if(!source||source.type!=='ecology_lab'||own(source,'schemaVersion',1)!==1)throw new Error('生态模型类型或版本无效。');
    const levels=integer(own(source,'levels',3),2,5),producerEnergy=integer(own(source,'producerEnergy',10000),0,1000000);
    const rates=own(source,'transferPercents',Array(levels-1).fill(10));
    if(!Array.isArray(rates)||rates.length!==levels-1)throw new Error('传递效率数量须比营养级少一项。');
    return {type:'ecology_lab',schemaVersion:1,levels,producerEnergy,transferPercents:rates.map(rate=>integer(rate,0,100))};
  }
  function checkedState(source,state,version){
    const config=validate(source);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==4||state.schemaVersion!==1||state.contentVersion!==version||
      !Object.hasOwn(state,'producerEnergy')||!Object.hasOwn(state,'transferPercents'))throw new Error('生态状态已过期或包含额外配置、结果、分数。');
    const checked=validate({...config,producerEnergy:state.producerEnergy,transferPercents:state.transferPercents});
    return {schemaVersion:1,contentVersion:version,producerEnergy:checked.producerEnergy,transferPercents:[...checked.transferPercents]};
  }
  function calculate(source,input,version){
    const config=validate(source),state=checkedState(config,input,version),energies=[state.producerEnergy],notTransferred=[];
    for(const rate of state.transferPercents){const energy=energies.at(-1),next=energy*rate/100;notTransferred.push(energy-next);energies.push(next);}
    return {...state,energies,notTransferred,levels:config.levels,energyUnit:'kJ/(m²·年)',kind:'exploration',scoringEligible:false,
      inputSource:'browser_report',resultSource:'program_calculation',dataKind:'illustrative_not_observed',model:'single_chain_assumed_trophic_transfer',
      sourceUrl:'https://openstax.org/books/biology-2e/pages/46-2-energy-flow-through-ecosystems'};
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion;
    const initial=()=>({schemaVersion:1,contentVersion:version,producerEnergy:config.producerEnergy,transferPercents:[...config.transferPercents]});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController(),bindings=[];
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='ecology_lab';
    frame.append(node('p','调整生产者净生产能量和逐级传递效率，比较同一面积、同一年度的各营养级生产能量。','il-instruction'));
    const controls=node('div','','il-lab-controls'),note=node('p','','il-note');note.setAttribute('role','status');
    const change=(kind='change')=>{update();options.onChange?.(checkedState(config,state,version),{kind});};
    function input(label,min,max,get,set){
      const row=node('label',label,'il-lab-control'),field=node('input');field.type='number';field.min=String(min);field.max=String(max);field.step='1';field.setAttribute('aria-label',label);
      listen(field,'input',()=>{
        if(!field.value.trim()||!field.validity.valid){note.textContent=`请输入 ${min} 至 ${max} 的整数，已保存的有效探索保留。`;return;}
        try{set(integer(Number(field.value),min,max));note.textContent='';change();}catch(error){note.textContent=error.message;}
      });
      bindings.push(()=>{field.value=String(get());});row.append(field);controls.append(row);
    }
    input('生产者净生产能量',0,1000000,()=>state.producerEnergy,value=>state.producerEnergy=value);
    for(let i=0;i<config.levels-1;i++)input(`${names[i]}至${names[i+1]}效率（%）`,0,100,()=>state.transferPercents[i],value=>state.transferPercents[i]=value);
    const chart=doc.createElementNS('http://www.w3.org/2000/svg','svg');chart.setAttribute('viewBox',`0 0 600 ${config.levels*36}`);chart.setAttribute('width','100%');chart.setAttribute('role','img');
    const table=node('table','','il-atom-table');table.append(node('caption','单链教学假设：生产能量与未向下一级传递的差额'));
    const head=node('tr');['营养级','生产能量','未传至下一级'].forEach(text=>head.append(node('th',text)));const body=node('tbody');table.append(head,body);
    const tableWrap=node('div');tableWrap.style.overflowX='auto';tableWrap.append(table);
    const result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');
    frame.append(controls,chart,node('p','统一单位：kJ/(m²·年)。','il-note'),tableWrap,result,
      node('p','自编教学参数，不是实测。10%不是固定定律；0%和100%仅用于计算边界。差额可能涉及未摄食、排遗、呼吸等路径，不等于全部变成热。','il-note'),
      node('p','只比较单链生产能量，不预测种群数量，不代表食物网、物质循环或已掌握课程。','il-note'));
    const link=node('a','能量流动依据：OpenStax Biology 2e 46.2');link.href=calculate(config,state,version).sourceUrl;link.target='_blank';link.rel='noopener noreferrer';frame.append(link,note);
    note.textContent=invalid?'旧草稿与当前内容不符，已从本课配置重新开始。':restored?'已恢复上次探索。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';listen(reset,'click',()=>{state=initial();note.textContent='已恢复本课教学参数。';change('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释请求未完成，可以稍后重试。';}finally{explain.disabled=false;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    const display=value=>Number(value.toPrecision(8)).toLocaleString('zh-CN',{maximumFractionDigits:8});
    function update(){
      bindings.forEach(bind=>bind());const observed=calculate(config,state,version);body.replaceChildren();chart.replaceChildren();
      chart.setAttribute('aria-label',observed.energies.map((energy,i)=>`${names[i]} ${display(energy)} ${observed.energyUnit}`).join('；'));
      observed.energies.forEach((energy,i)=>{
        const row=node('tr');[names[i],display(energy),i<config.levels-1?display(observed.notTransferred[i]):'不再计算下一级'].forEach(text=>row.append(node('td',text)));body.append(row);
        const bar=doc.createElementNS(chart.namespaceURI,'rect');bar.setAttribute('x','0');bar.setAttribute('y',String(i*36+4));bar.setAttribute('height','24');bar.setAttribute('width',String(state.producerEnergy?energy/state.producerEnergy*600:0));bar.setAttribute('fill','var(--dc-accent,#3d61ce)');chart.append(bar);
      });
      result.textContent=`按当前假设，${names[config.levels-1]}生产能量为 ${display(observed.energies.at(-1))} ${observed.energyUnit}。探索不计入成绩。`;
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
