/* 水平面上从静止起步的受力比较；不模拟运动轨迹，不作为实测或成绩。 */
(function(root,factory){
  const api=factory();
  if(typeof module==='object'&&module.exports)module.exports=api;
  else root.GangyiInteractiveForces=api;
})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const fields=['massKg','appliedForceN','staticCoefficient','kineticCoefficient'];
  const sourceUrl='https://openstax.org/books/university-physics-volume-1/pages/6-2-friction';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  function number(value,low,high){
    if(typeof value!=='number'||!Number.isFinite(value)||value<low||value>high)throw new Error('受力参数超出输入范围。');
    return value;
  }
  function parameters(value){
    const result={massKg:number(value.massKg,.1,100),appliedForceN:number(value.appliedForceN,-100,100),
      staticCoefficient:number(value.staticCoefficient,0,2),kineticCoefficient:number(value.kineticCoefficient,0,2)};
    if(result.kineticCoefficient>result.staticCoefficient)throw new Error('动摩擦系数不能大于静摩擦系数；请调整后继续，已保存的有效探索保留。');
    return result;
  }
  function validate(source){
    if(!source||Array.isArray(source)||source.type!=='force_lab'||own(source,'schemaVersion',1)!==1)throw new Error('受力实验类型或版本无效。');
    return {type:'force_lab',schemaVersion:1,...parameters({massKg:own(source,'massKg',2),appliedForceN:own(source,'appliedForceN',5),
      staticCoefficient:own(source,'staticCoefficient',.4),kineticCoefficient:own(source,'kineticCoefficient',.3)}),
      gravityMps2:number(own(source,'gravityMps2',9.8),.1,20)};
  }
  function checkedState(source,state,version){
    validate(source);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==6||
      state.schemaVersion!==1||state.contentVersion!==version||fields.some(key=>!Object.hasOwn(state,key)))
      throw new Error('受力状态已过期或包含额外配置、结果、分数。');
    return {schemaVersion:1,contentVersion:version,...parameters(state)};
  }
  function calculate(source,input,version){
    const config=validate(source),state=checkedState(config,input,version);
    const normalForceN=state.massKg*config.gravityMps2,maximumStaticFrictionN=state.staticCoefficient*normalForceN;
    const tolerance=32*Number.EPSILON*Math.max(Math.abs(state.appliedForceN),maximumStaticFrictionN);
    const excess=Math.abs(state.appliedForceN)-maximumStaticFrictionN;
    const startsSliding=excess>tolerance;
    const frictionForceN=startsSliding?-Math.sign(state.appliedForceN)*state.kineticCoefficient*normalForceN:-state.appliedForceN;
    const netForceN=startsSliding?state.appliedForceN+frictionForceN:0;
    return {...state,gravityMps2:config.gravityMps2,normalForceN,weightN:normalForceN,maximumStaticFrictionN,
      frictionForceN:frictionForceN||0,netForceN,accelerationMps2:netForceN/state.massKg,
      regime:startsSliding?'starts_sliding':'static',frictionKind:startsSliding?'kinetic':'static',
      atStaticLimit:!startsSliding&&maximumStaticFrictionN>0&&Math.abs(excess)<=tolerance,
      kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:'program_calculation',
      dataKind:'idealized_teaching_model',model:'horizontal_coulomb_friction_from_rest',forceUnit:'N',accelerationUnit:'m/s²',sourceUrl};
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion;
    const initial=()=>({schemaVersion:1,contentVersion:version,...Object.fromEntries(fields.map(key=>[key,config[key]]))});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController(),bindings=[];
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const display=value=>Number(value).toLocaleString('zh-CN',{maximumSignificantDigits:8});
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='force_lab';
    frame.append(node('p',`每次都把物体放在水平面上，从静止开始比较。向右为正，恒定重力 ${display(config.gravityMps2)} m/s²。`,'il-instruction'),
      node('p','逐渐增加拉力，找出还能保持静止的最大值；再反向施力，比较摩擦方向。将两种摩擦系数调为0，保持拉力不变，比较不同质量的加速度。','il-note'));
    const controls=node('div','','il-lab-controls'),note=node('p','','il-note');note.setAttribute('role','status');
    const change=(kind='change')=>{update();options.onChange?.(checkedState(config,state,version),{kind});};
    function input(label,key,min,max,step){
      const row=node('label',label,'il-lab-control'),field=node('input');field.type='number';field.min=String(min);field.max=String(max);field.step='any';field.setAttribute('aria-label',label);
      listen(field,'keydown',event=>{
        if(!['ArrowUp','ArrowDown'].includes(event.key)||event.ctrlKey||event.metaKey||event.altKey)return;
        event.preventDefault();const current=field.value.trim()?Number(field.value):state[key];if(!Number.isFinite(current))return;
        field.value=String(Math.max(min,Math.min(max,Number((current+(event.key==='ArrowUp'?step:-step)).toPrecision(12)))));
        field.dispatchEvent(new doc.defaultView.Event('input',{bubbles:true}));
      });
      listen(field,'input',()=>{
        if(!field.value.trim()||field.validity.badInput){note.textContent='请填写范围内的数值，已保存的有效探索保留。';return;}
        try{const next=checkedState(config,{...state,[key]:number(Number(field.value),min,max)},version);state=next;note.textContent='';change();}
        catch(error){note.textContent=error.message;}
      });
      bindings.push(()=>{field.value=String(state[key]);});row.append(field);controls.append(row);
    }
    input('质量（kg）','massKg',.1,100,.1);input('水平拉力（N，向右为正）','appliedForceN',-100,100,.1);
    input('静摩擦系数 μs','staticCoefficient',0,2,.01);input('动摩擦系数 μk','kineticCoefficient',0,2,.01);
    const chart=node('div');chart.dataset.forceChart='true';chart.setAttribute('role','img');
    const result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');
    const table=node('table','','il-atom-table');table.append(node('caption','受力读数：水平量向右为正，重力与支持力列大小'));
    const head=node('tr');head.append(node('th','物理量'),node('th','数值'));const body=node('tbody');table.append(head,body);
    const wrap=node('div');wrap.style.overflowX='auto';wrap.append(table);
    frame.append(controls,note,chart,node('p','三行箭头共用比例：向右为正、向左为负，零力不画箭头。合力是计算结果，不是额外施加的力。','il-note'),result,wrap,
      node('p','静摩擦会随拉力变化，最大值为 μs·N；它不总等于最大值。恰好达到最大值时仍取静止的极限状态。超过后使用 μk·N，显示刚开始滑动时的加速度 a=合力/m。','il-note'),
      node('p','理想水平面教学模型，系数为可调整的假设值，不是实测材料数据。只讨论静止起步，不能用于已在滑动的物体；不推算后续速度、位置、停止或反向运动，不含斜面、转动及空气阻力，探索不计成绩。','il-note'));
    const link=node('a','静摩擦与动摩擦依据：OpenStax 6.2');link.href=sourceUrl;link.target='_blank';link.rel='noopener noreferrer';frame.append(link);
    note.textContent=invalid?'旧草稿与当前内容不符，已按本课配置重新开始。':restored?'已恢复上次探索。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';
    listen(reset,'click',()=>{state=initial();note.textContent='已恢复本课的初始比较参数。';change('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{
      explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释请求未完成，可以稍后重试。';}finally{explain.disabled=false;}
    });actions.append(explain);}
    frame.append(actions);host.append(frame);
    function update(){
      bindings.forEach(bind=>bind());const observed=calculate(config,state,version);body.replaceChildren();chart.replaceChildren();
      const horizontal=[['水平拉力',state.appliedForceN],['摩擦力',observed.frictionForceN],['水平合力',observed.netForceN]];
      const extent=Math.max(1,...horizontal.map(([,value])=>Math.abs(value)));
      const svg=(tag,attrs)=>{const value=doc.createElementNS('http://www.w3.org/2000/svg',tag);for(const [key,text] of Object.entries(attrs))value.setAttribute(key,String(text));return value;};
      for(const [label,value] of horizontal){
        const band=node('div'),graphic=svg('svg',{viewBox:'0 0 600 26',width:'100%',height:26,'aria-hidden':'true'});
        graphic.append(svg('line',{x1:300,x2:300,y1:0,y2:26,stroke:'var(--dc-border,#8da0bd)'}));
        if(value!==0){const end=300+value/extent*280,direction=Math.sign(value);
          graphic.append(svg('line',{x1:300,x2:end,y1:13,y2:13,stroke:'var(--dc-accent,#3d61ce)','stroke-width':3}),
            svg('path',{d:`M ${end-direction*7} 7 L ${end} 13 L ${end-direction*7} 19`,fill:'none',stroke:'var(--dc-accent,#3d61ce)','stroke-width':3}));
        }
        band.append(node('span',`${label} ${display(value)} N`),graphic);chart.append(band);
      }
      chart.setAttribute('aria-label',horizontal.map(([label,value])=>`${label} ${display(value)} N`).join('；'));
      const rows=[['重力大小',observed.weightN,'N'],['支持力大小',observed.normalForceN,'N'],
        ['最大静摩擦力',observed.maximumStaticFrictionN,'N'],[observed.frictionKind==='static'?'实际静摩擦力':'刚开始滑动的摩擦力',observed.frictionForceN,'N'],
        ['水平合力',observed.netForceN,'N'],['加速度',observed.accelerationMps2,'m/s²']];
      for(const [label,value,unit] of rows){const row=node('tr');row.append(node('th',label),node('td',`${display(value)} ${unit}`));body.append(row);}
      result.textContent=observed.regime==='static'?`保持静止${observed.atStaticLimit?'（达到静摩擦极限）':''}：实际静摩擦力 ${display(observed.frictionForceN)} N，合力 0 N，加速度 0 m/s²。`:
        `开始向${observed.netForceN>0?'右':'左'}滑动：动摩擦力 ${display(observed.frictionForceN)} N，合力 ${display(observed.netForceN)} N，加速度 ${display(observed.accelerationMps2)} m/s²。`;
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
