/* 恒定重力与给定非保守功下的能量预算；不模拟轨迹，不作为实验测量或成绩。 */
(function(root,factory){
  const api=factory();
  if(typeof module==='object'&&module.exports)module.exports=api;
  else root.GangyiInteractiveEnergy=api;
})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  const sourceUrl='https://openstax.org/books/college-physics-ap-courses-2e/pages/7-4-conservative-forces-and-potential-energy';
  function number(value,min,max){
    if(typeof value!=='number'||!Number.isFinite(value)||value<min||value>max)throw new Error('能量模型参数超出输入范围。');
    return value;
  }
  function validate(source){
    if(!source||Array.isArray(source)||source.type!=='energy_lab'||own(source,'schemaVersion',1)!==1)throw new Error('能量模型类型或版本无效。');
    return {type:'energy_lab',schemaVersion:1,
      massKg:number(own(source,'massKg',2),.01,10000),gravityMps2:number(own(source,'gravityMps2',9.8),.1,50),
      initialHeightM:number(own(source,'initialHeightM',10),-1000,1000),initialSpeedMps:number(own(source,'initialSpeedMps',0),0,1000),
      zeroHeightM:number(own(source,'zeroHeightM',0),-1000,1000),heightM:number(own(source,'heightM',0),-1000,1000),
      nonConservativeWorkJ:number(own(source,'nonConservativeWorkJ',0),-1000000,1000000)};
  }
  function checkedState(source,state,version){
    validate(source);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==5||
      state.schemaVersion!==1||state.contentVersion!==version||!Object.hasOwn(state,'massKg')||!Object.hasOwn(state,'heightM')||!Object.hasOwn(state,'nonConservativeWorkJ'))throw new Error('能量状态已过期或包含额外配置、结果、分数。');
    return {schemaVersion:1,contentVersion:version,massKg:number(state.massKg,.01,10000),heightM:number(state.heightM,-1000,1000),
      nonConservativeWorkJ:number(state.nonConservativeWorkJ,-1000000,1000000)};
  }
  function calculate(source,input,version){
    const config=validate(source),state=checkedState(config,input,version),mass=state.massKg,gravity=config.gravityMps2;
    const initialKineticJ=.5*mass*config.initialSpeedMps*config.initialSpeedMps;
    const initialPotentialJ=mass*gravity*(config.initialHeightM-config.zeroHeightM);
    const candidatePotentialJ=mass*gravity*(state.heightM-config.zeroHeightM);
    const gravityWorkJ=mass*gravity*(config.initialHeightM-state.heightM),work=state.nonConservativeWorkJ;
    const kineticBudgetJ=initialKineticJ+gravityWorkJ+work;
    const tolerance=64*Number.EPSILON*Math.max(1,Math.abs(initialKineticJ),Math.abs(gravityWorkJ),Math.abs(work));
    const energyFeasible=kineticBudgetJ>=-tolerance,kinetic=Math.max(0,kineticBudgetJ);
    return {...state,gravityMps2:gravity,initialHeightM:config.initialHeightM,initialSpeedMps:config.initialSpeedMps,zeroHeightM:config.zeroHeightM,
      initialKineticJ,initialPotentialJ,initialMechanicalJ:initialKineticJ+initialPotentialJ,
      availableMechanicalJ:initialKineticJ+initialPotentialJ+work,candidatePotentialJ,gravityWorkJ,kineticBudgetJ,energyFeasible,
      kineticJ:energyFeasible?kinetic:null,speedMps:energyFeasible?Math.sqrt(2*kinetic/mass):null,
      mechanicalJ:energyFeasible?kinetic+candidatePotentialJ:null,energyDeficitJ:energyFeasible?0:-kineticBudgetJ,
      balanceResidualJ:energyFeasible?kinetic-initialKineticJ-gravityWorkJ-work:null,
      energyUnit:'J',speedUnit:'m/s',kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:'program_calculation',
      dataKind:'idealized_teaching_model',model:'constant_gravity_work_energy_budget',sourceUrl};
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion;
    const initial=()=>({schemaVersion:1,contentVersion:version,massKg:config.massKg,heightM:config.heightM,nonConservativeWorkJ:config.nonConservativeWorkJ});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController(),bindings=[];
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const display=value=>Number(value).toLocaleString('zh-CN',{maximumSignificantDigits:8});
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='energy_lab';
    frame.append(node('p',`初始高度 ${display(config.initialHeightM)} m、初始速率 ${display(config.initialSpeedMps)} m/s，恒定重力 ${display(config.gravityMps2)} m/s²；零势能参考高度为 ${display(config.zeroHeightM)} m。`,'il-instruction'));
    frame.append(node('p','比较不同质量、候选高度和额外非保守功，判断能量预算是否允许这个高度，再解释动能、势能怎样变化。','il-note'));
    const controls=node('div','','il-lab-controls'),note=node('p','','il-note');note.setAttribute('role','status');
    const change=(kind='change')=>{update();options.onChange?.(checkedState(config,state,version),{kind});};
    function input(label,key,min,max,step){
      const row=node('label',label,'il-lab-control'),field=node('input');field.type='number';field.min=String(min);field.max=String(max);field.step='any';field.setAttribute('aria-label',label);
      // 领域允许范围内任意有限小数；键盘步长不作为浏览器表单的额外限制。
      listen(field,'keydown',event=>{
        if(!['ArrowUp','ArrowDown'].includes(event.key)||event.ctrlKey||event.metaKey||event.altKey)return;
        event.preventDefault();
        const current=field.value.trim()?Number(field.value):state[key];if(!Number.isFinite(current))return;
        field.value=String(Math.max(min,Math.min(max,Number((current+(event.key==='ArrowUp'?step:-step)).toPrecision(12)))));
        field.dispatchEvent(new doc.defaultView.Event('input',{bubbles:true}));
      });
      listen(field,'input',()=>{
        if(!field.value.trim()||field.validity.badInput){note.textContent='请填写范围内的数值，已保存的有效探索保留。';return;}
        try{state[key]=number(Number(field.value),min,max);note.textContent='';change();}catch(error){note.textContent=error.message;}
      });
      bindings.push(()=>{field.value=String(state[key]);});row.append(field);controls.append(row);
    }
    input('质量（kg）','massKg',.01,10000,.01);
    input('候选高度（m）','heightM',-1000,1000,.1);
    input('额外非保守功（J）','nonConservativeWorkJ',-1000000,1000000,.1);
    // 标签使用正常HTML字号，窄屏不随图形缩小；每行能量条共用零点。
    const chart=node('div');chart.dataset.energyChart='true';chart.setAttribute('role','img');
    const table=node('table','','il-atom-table');table.append(node('caption','能量比较（J）：同一模型条件下，参考高度保持一致'));
    const head=node('tr');head.append(node('th','物理量'),node('th','数值（J）'));const body=node('tbody');table.append(head,body);
    const tableWrap=node('div');tableWrap.style.overflowX='auto';tableWrap.append(table);
    const result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');
    frame.append(controls,chart,node('p','图中竖线为零；正值向右、负值向左，精确数值见表格。','il-note'),tableWrap,result,
      node('p','正功增加这份机械能预算，负功减少预算；负功不全等于热。势能可以为负，动能不能为负。改变质量表示比较不同模型，不是在运动中改变同一物体的质量。','il-note'),
      node('p','这是理想教学模型，不是实验测量。只计恒定重力势能和给定非保守功，不含弹簧、转动、碰撞，也不推算路线、方向或时间。能量预算允许只是必要条件，不等于真实轨迹一定可达，探索不计成绩。','il-note'));
    const link=node('a','机械能与非保守功依据：OpenStax 7.4');link.href=sourceUrl;link.target='_blank';link.rel='noopener noreferrer';frame.append(link,note);
    note.textContent=invalid?'旧草稿与当前内容不符，已按本课配置重新开始。':restored?'已恢复上次探索。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';
    listen(reset,'click',()=>{state=initial();note.textContent='已恢复本课的初始比较参数。';change('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释请求未完成，可以稍后重试。';}finally{explain.disabled=false;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    function update(){
      bindings.forEach(bind=>bind());const observed=calculate(config,state,version);body.replaceChildren();chart.replaceChildren();
      const rows=[['初始动能',observed.initialKineticJ],['初始势能',observed.initialPotentialJ],['含额外功的机械能预算',observed.availableMechanicalJ],['候选高度的势能',observed.candidatePotentialJ],['对应动能',observed.kineticJ]];
      const extent=Math.max(1,...rows.filter(([,value])=>value!==null).map(([,value])=>Math.abs(value)));
      const svg=(tag,attributes)=>{const value=doc.createElementNS('http://www.w3.org/2000/svg',tag);for(const [key,text] of Object.entries(attributes))value.setAttribute(key,String(text));return value;};
      rows.forEach(([label,value])=>{
        const row=node('tr');row.append(node('th',label),node('td',value===null?'能量预算不足，无对应状态':display(value)));body.append(row);
        const band=node('div'),labelNode=node('span',label);labelNode.style.display='block';
        const graphic=svg('svg',{viewBox:'0 0 600 22',width:'100%',height:22,'aria-hidden':'true'});
        graphic.append(svg('line',{x1:300,x2:300,y1:0,y2:22,stroke:'var(--dc-border,#8da0bd)'}));
        if(value!==null){const width=Math.abs(value)/extent*280;graphic.append(svg('rect',{x:value<0?300-width:300,y:3,width,height:16,fill:'var(--dc-accent,#3d61ce)'}));}
        band.append(labelNode,graphic);chart.append(band);
      });
      chart.setAttribute('aria-label',rows.map(([label,value])=>`${label} ${value===null?'无对应状态':display(value)+' J'}`).join('；')+'；中线为零，负值在左侧。');
      result.textContent=observed.energyFeasible?`能量预算允许：对应动能 ${display(observed.kineticJ)} J，速率大小 ${display(observed.speedMps)} m/s。`:
        `能量预算不足 ${display(observed.energyDeficitJ)} J：这个假设高度没有对应的物理动能或速率。`;
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
