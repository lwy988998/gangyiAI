/* 注册中性分子的电子对记账；不预测稳定性、空间构型、极性或反应。 */
(function(root,factory){
  const data=typeof module==='object'&&module.exports?require('./lewis-molecules-data.js'):root.GangyiLewisMolecules;
  const api=factory(data);if(typeof module==='object'&&module.exports)module.exports=api;else root.GangyiInteractiveLewis=api;
})(typeof globalThis==='object'?globalThis:this,function(data){
  'use strict';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  function integer(value,min,max){if(typeof value!=='number'||!Number.isInteger(value)||value<min||value>max)throw new Error('电子对或原子索引须为范围内的整数。');return value;}
  function molecule(id){const value=data.molecules.find(row=>row.id===id);if(!value)throw new Error('这个分子尚未注册。');return value;}
  function counts(values,count,max){if(!Array.isArray(values)||values.length!==count)throw new Error('电子对数量与本分子的原子或连接不符。');return values.map(value=>integer(value,0,max));}
  // 只为图示留出间距，不推导VSEPR或真实键角；孤电子对避开固定连接方向。
  function lonePairAngles(row,index){
    const [,x,y]=row.atoms[index],blocked=row.bonds.filter(([a,b])=>a===index||b===index).map(([a,b])=>{
      const [,nx,ny]=row.atoms[a===index?b:a];return Math.atan2(ny-y,nx-x);
    }),selected=[];
    const distance=(a,b)=>Math.abs(Math.atan2(Math.sin(a-b),Math.cos(a-b)));
    for(let count=0;count<4;count++){
      let best=0,clearance=-1;
      for(let candidate=0;candidate<16;candidate++){
        const angle=-Math.PI/2+candidate*Math.PI/8,space=Math.min(...blocked.concat(selected).map(other=>distance(angle,other)));
        if(space>clearance+1e-9){best=angle;clearance=space;}
      }
      selected.push(best);
    }
    return selected;
  }
  function validate(source){
    if(!source||Array.isArray(source)||source.type!=='lewis_lab'||own(source,'schemaVersion',1)!==1||own(source,'datasetId',data.id)!==data.id)throw new Error('Lewis组件类型或资料版本无效。');
    const row=molecule(own(source,'moleculeId','h2o'));
    return {type:'lewis_lab',schemaVersion:1,datasetId:data.id,moleculeId:row.id,
      initialBondOrders:counts(own(source,'initialBondOrders',row.bondOrders),row.bonds.length,3),initialLonePairs:counts(own(source,'initialLonePairs',row.lonePairs),row.atoms.length,4)};
  }
  function checkedState(source,state,version){
    const config=validate(source),row=molecule(config.moleculeId);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==5||state.schemaVersion!==1||state.contentVersion!==version||!Object.hasOwn(state,'bondOrders')||!Object.hasOwn(state,'lonePairs')||!Object.hasOwn(state,'selectedAtom'))throw new Error('Lewis状态过期或包含固定配置、结果、分数。');
    return {schemaVersion:1,contentVersion:version,bondOrders:counts(state.bondOrders,row.bonds.length,3),lonePairs:counts(state.lonePairs,row.atoms.length,4),selectedAtom:integer(state.selectedAtom,0,row.atoms.length-1)};
  }
  function calculate(source,input,version){
    const config=validate(source),row=molecule(config.moleculeId),state=checkedState(config,input,version),sums=row.atoms.map(()=>0);
    let sharedPairs=0,lonePairTotal=0,expected=0,formalChargeSum=0;
    row.bonds.forEach(([a,b],index)=>{const pairs=state.bondOrders[index];sums[a]+=pairs;sums[b]+=pairs;sharedPairs+=pairs;});
    const atoms=row.atoms.map(([symbol],index)=>{
      const valence=data.valenceElectrons[symbol],pairs=state.lonePairs[index],around=2*(pairs+sums[index]),target=symbol==='H'?2:8;
      const formalCharge=valence-2*pairs-sums[index];expected+=valence;lonePairTotal+=pairs;formalChargeSum+=formalCharge;
      return {index,symbol,valenceElectrons:valence,lonePairs:pairs,sharedPairsAround:sums[index],shellElectrons:around,targetShellElectrons:target,shellStatus:around<target?'under':around>target?'over':'met',formalCharge};
    });
    const assignedElectrons=2*(sharedPairs+lonePairTotal),balanced=assignedElectrons===expected,allShells=atoms.every(atom=>atom.shellStatus==='met');
    return {...state,datasetId:data.id,moleculeId:row.id,formula:row.formula,atoms,selectedAtomFacts:atoms[state.selectedAtom],
      expectedValenceElectrons:expected,assignedElectrons,electronDifference:assignedElectrons-expected,sharedPairs,lonePairTotal,formalChargeSum,
      hasFormalChargeSeparation:atoms.some(atom=>atom.formalCharge!==0),electronBudgetBalanced:balanced,allShellTargetsMet:allShells,
      lewisBookkeepingConsistent:balanced&&allShells,kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:'program_calculation',
      model:'registered_neutral_lewis_electron_pairs',sourceUrls:[...data.sourceUrls]};
  }
  function mount(host,source,options={}){
    const config=validate(source),row=molecule(config.moleculeId),version=options.contentVersion,doc=host.ownerDocument;
    const initial=()=>({schemaVersion:1,contentVersion:version,bondOrders:[...config.initialBondOrders],lonePairs:[...config.initialLonePairs],selectedAtom:0});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const controller=new AbortController(),listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal}),bindings=[];
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='lewis_lab';
    frame.append(node('h3',`${row.name} ${row.formula}：电子对怎样分配`),node('p','改变每条连接上的共享电子对和各原子的孤电子对，再核对总电子数与各原子的二电子／八电子目标。','il-instruction'));
    const controls=node('div','','il-lab-controls'),note=node('p','','il-note');note.setAttribute('role','status');
    const change=(kind='change')=>{update();options.onChange?.(checkedState(config,state,version),{kind});};
    function countInput(label,values,index,max){
      const wrapper=node('label',label,'il-lab-control'),input=node('input');input.type='number';input.min='0';input.max=String(max);input.step='1';input.setAttribute('aria-label',label);
      bindings.push(()=>{input.value=String(state[values][index]);});
      listen(input,'input',()=>{
        if(!input.value.trim()||input.validity.badInput){note.textContent='请填写范围内的整数，已保存的有效操作保留。';return;}
        try{state[values][index]=integer(Number(input.value),0,max);note.textContent='';change();}catch(error){note.textContent=error.message;}
      });wrapper.append(input);controls.append(wrapper);
    }
    row.bonds.forEach(([a,b],index)=>countInput(`原子${a+1} ${row.atoms[a][0]}—原子${b+1} ${row.atoms[b][0]}共享电子对`,'bondOrders',index,3));
    row.atoms.forEach(([symbol],index)=>countInput(`原子${index+1} ${symbol}孤电子对`,'lonePairs',index,4));
    const selectionLabel=node('label','当前原子','il-lab-control'),selection=node('select');selection.setAttribute('aria-label','当前原子');
    row.atoms.forEach(([symbol],index)=>{const option=node('option',`原子${index+1} ${symbol}`);option.value=String(index);selection.append(option);});
    listen(selection,'change',()=>{state.selectedAtom=Number(selection.value);change();});bindings.push(()=>{selection.value=String(state.selectedAtom);});selectionLabel.append(selection);controls.append(selectionLabel);
    const svg=(tag,attributes)=>{const value=doc.createElementNS('http://www.w3.org/2000/svg',tag);for(const [key,text] of Object.entries(attributes))value.setAttribute(key,String(text));return value;};
    const chart=svg('svg',{viewBox:'0 -25 400 360',width:'100%',height:360,role:'img'});chart.style.maxWidth='560px';chart.style.height='auto';chart.style.display='block';
    const result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');const details=node('p','','il-note');
    const table=node('table','','il-atom-table');table.append(node('caption','各原子的电子记账'));const head=node('tr');['原子','周围电子／目标','形式电荷'].forEach(text=>head.append(node('th',text)));const body=node('tbody');table.append(head,body);
    frame.append(controls,chart,node('p','线条表示共享电子对，圆点表示孤电子对；位置只用于排版，不表示真实键长、键角或空间构型。','il-note'),result,details,table,
      node('p','形式电荷是均分成键电子后的记账量，不是实际电荷或氧化数。满足这两项记账条件，不证明结构唯一、最稳定或真实存在。','il-note'),
      node('p','这里只探索七种注册中性分子的配对电子式。不处理离子、奇电子、扩展八隅体、金属、共振混合或轨道；氧气图也不能解释真实自旋与顺磁性。不预测反应、极性或键能，探索不计成绩。','il-note'));
    const links=node('p','','il-note');data.sourceUrls.forEach((url,index)=>{const link=node('a',index?'形式电荷依据（OpenStax 7.4）':'电子式依据（OpenStax 7.3）');link.href=url;link.target='_blank';link.rel='noopener noreferrer';links.append(link,doc.createTextNode(' '));});frame.append(links,note);
    note.textContent=invalid?'旧草稿与本课内容不符，已重新开始。':restored?'已恢复上次电子对分配。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';listen(reset,'click',()=>{state=initial();note.textContent='已恢复本课的初始电子对分配。';change('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释未完成，可以稍后重试。';}finally{explain.disabled=false;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    function update(){
      bindings.forEach(bind=>bind());const value=calculate(config,state,version);chart.replaceChildren();body.replaceChildren();
      row.bonds.forEach(([a,b],index)=>{
        const [,ax,ay]=row.atoms[a],[,bx,by]=row.atoms[b],dx=bx-ax,dy=by-ay,length=Math.hypot(dx,dy),pairs=state.bondOrders[index];
        for(let k=0;k<pairs;k++){const shift=(k-(pairs-1)/2)*9;chart.append(svg('line',{x1:ax+dx/length*28-dy/length*shift,y1:ay+dy/length*28+dx/length*shift,x2:bx-dx/length*28-dy/length*shift,y2:by-dy/length*28+dx/length*shift,stroke:'var(--dc-accent,#3d61ce)','stroke-width':3}));}
      });
      row.atoms.forEach(([symbol,x,y],index)=>{
        chart.append(svg('circle',{cx:x,cy:y,r:25,fill:index===state.selectedAtom?'var(--dc-soft,#eef3ff)':'var(--dc-surface,#fff)',stroke:'var(--dc-accent,#3d61ce)','stroke-width':index===state.selectedAtom?3:1}));
        const label=svg('text',{x,y:y+8,'text-anchor':'middle','font-size':26,fill:'var(--dc-text,#182c4d)'});label.textContent=symbol;chart.append(label);
        const charge=value.atoms[index].formalCharge;
        if(charge){const text=svg('text',{x:x+26,y:y-25,'font-size':17,fill:'var(--dc-text,#182c4d)'});text.textContent=charge>0?'+'+charge:String(charge);chart.append(text);}
        const pairAngles=lonePairAngles(row,index);
        for(let k=0;k<state.lonePairs[index];k++){const angle=pairAngles[k],cx=x+Math.cos(angle)*37,cy=y+Math.sin(angle)*37;for(const sign of [-1,1])chart.append(svg('circle',{cx:cx-Math.sin(angle)*sign*4,cy:cy+Math.cos(angle)*sign*4,r:2.5,fill:'var(--dc-text,#182c4d)'}));}
        const tr=node('tr');tr.append(node('th',`${index+1} ${symbol}`),node('td',`${value.atoms[index].shellElectrons}／${value.atoms[index].targetShellElectrons}`),node('td',String(charge)));body.append(tr);
      });
      chart.setAttribute('aria-label',`${row.formula}电子对示意；`+value.atoms.map(atom=>`原子${atom.index+1} ${atom.symbol}，孤电子对${atom.lonePairs}，周围电子${atom.shellElectrons}，形式电荷${atom.formalCharge}`).join('；'));
      result.textContent=`中性分子应有 ${value.expectedValenceElectrons} 个价电子，当前分配 ${value.assignedElectrons} 个。`+(value.electronDifference===0?'电子总数相符。':value.electronDifference>0?`多分配 ${value.electronDifference} 个。`:`少分配 ${-value.electronDifference} 个。`)+(value.allShellTargetsMet?'各原子的二／八电子目标都满足。':'至少一个原子未满足二／八电子目标。')+(value.lewisBookkeepingConsistent?'这两项记账条件均满足，仍需结合模型局限解释。':'请比较不符之处，再解释如何调整。');
      const atom=value.selectedAtomFacts;details.textContent=`当前原子${atom.index+1} ${atom.symbol}：孤电子 ${2*atom.lonePairs} 个，成键电子均分后归属 ${atom.sharedPairsAround} 个；形式电荷 = ${atom.valenceElectrons} − ${2*atom.lonePairs} − ${atom.sharedPairsAround} = ${atom.formalCharge}。`;
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
