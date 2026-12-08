/* AI现场编写控件、绘图与有限表达式程序；不求值JavaScript，不注入HTML。 */
(function(root,factory){
  const api=factory();
  if(typeof module==='object'&&module.exports)module.exports=api;
  else root.GangyiGeneratedInteraction=api;
})(typeof globalThis==='object'?globalThis:this,function(){
  'use strict';
  const operations={sin:1,cos:1,tan:1,sqrt:1,abs:1,neg:1,if:3,clamp:3,'+':2,'-':2,'*':2,'/':2,pow:2,min:2,max:2,lt:2,le:2,eq:2};
  const assert=(valid,message)=>{if(!valid)throw new Error('生成互动：'+message);};
  const object=value=>value!==null&&typeof value==='object'&&!Array.isArray(value);
  const number=(value,low=-1e9,high=1e9)=>{assert(typeof value==='number'&&Number.isFinite(value)&&value>=low&&value<=high,'需要范围内的有限数值');return value;};
  const text=(value,max=400)=>{assert(typeof value==='string'&&value.length>0&&new TextEncoder().encode(value).length<=max,'文字为空或过长');return value;};
  function studentText(value){
    assert(typeof value==='string','学生回答须为文字');
    assert(new TextEncoder().encode(value).length<=480,'每项回答最多约160个汉字（480字节），请缩短后再保存');
    assert(!/[\u0000-\u0008\u000B-\u001F\u007F\uD800-\uDFFF]/u.test(value),'回答含无效字符');
  }
  const id=value=>{text(value,32);assert(/^[a-zA-Z_][a-zA-Z_0-9]*$/.test(value)&&!['__proto__','constructor','prototype'].includes(value),'变量名称无效');return value;};
  const fields=(value,allowed)=>{assert(object(value)&&Object.keys(value).every(key=>allowed.includes(key)),'对象包含未支持字段');};
  const list=(value,max,min=0)=>assert(Array.isArray(value)&&value.length>=min&&value.length<=max,'列表长度越界');
  const inputValue=(item,value)=>{number(value,item.min,item.max);if(['select','toggle'].includes(item.control))assert(Number.isInteger(value),'选项或开关需要有效的整数状态');return value;};
  function expression(expr,names,meter,depth=0){
    assert(--meter.left>=0&&depth<=16,'表达式超过指令或深度限制');
    if(typeof expr==='number'){number(expr);return;}
    if(typeof expr==='string'){assert(names.has(expr),'变量不存在或被前向引用');return;}
    assert(Array.isArray(expr)&&typeof expr[0]==='string'&&Object.hasOwn(operations,expr[0])&&expr.length===operations[expr[0]]+1,'表达式或运算参数无效');
    expr.slice(1).forEach(value=>expression(value,names,meter,depth+1));
  }
  function evaluate(expr,env,meter){
    assert(--meter.left>=0,'运行指令预算耗尽');
    if(typeof expr==='number')return number(expr);
    if(typeof expr==='string')return env[expr];
    const op=expr[0],a=evaluate(expr[1],env,meter);
    if(op==='if')return evaluate(expr[a!==0?2:3],env,meter);
    let value;
    if(op==='neg')value=-a;
    else if(['sin','cos','tan','sqrt','abs'].includes(op))value=Math[op](a);
    else{
      const b=evaluate(expr[2],env,meter);
      if(op==='+')value=a+b;
      else if(op==='-')value=a-b;
      else if(op==='*')value=a*b;
      else if(op==='/'){assert(b!==0,'计算遇到除零，请修改参数或生成规则');value=a/b;}
      else if(op==='pow')value=Math.pow(a,b);
      else if(op==='min')value=Math.min(a,b);
      else if(op==='max')value=Math.max(a,b);
      else if(op==='lt')value=Number(a<b);
      else if(op==='le')value=Number(a<=b);
      else if(op==='eq')value=Number(a===b);
      else if(op==='clamp'){const c=evaluate(expr[3],env,meter);assert(b<=c,'clamp范围颠倒');value=Math.max(b,Math.min(c,a));}
    }
    return number(value);
  }
  function validate(source){
    assert(object(source)&&source.type==='generated_lab'&&new TextEncoder().encode(JSON.stringify(source)).length<=48000,'类型无效或程序过长');
    fields(source,['type','schemaVersion','objective','assumptions','variables','derived','scene','readouts','actions','textInputs','id','title','caption','status']);
    assert(source.schemaVersion===undefined||source.schemaVersion===1,'协议版本不支持');
    const config={type:'generated_lab',schemaVersion:1,objective:text(source.objective),assumptions:text(source.assumptions,1200)};
    list(source.variables,16,Object.hasOwn(source,'textInputs')?0:1);
    list(source.derived,32);list(source.scene,64);list(source.readouts,16);list(source.actions,8);
    const names=new Set(),writable=new Set(),draggable=new Set(),meter={left:4096};
    for(const item of source.variables){
      fields(item,['id','label','min','max','step','initial','control','options']);id(item.id);assert(!names.has(item.id),'变量重复');names.add(item.id);writable.add(item.id);
      text(item.label,160);number(item.min,-1e6,1e6);number(item.max,-1e6,1e6);assert(item.min<item.max,'变量上下界无效');number(item.initial,item.min,item.max);number(item.step,1e-6,item.max-item.min);
      assert(['range','number','hidden','select','toggle'].includes(item.control),'控件类型无效');
      if(item.control==='select'){
        list(item.options,16,2);item.options.forEach(option=>text(option,160));assert(new Set(item.options).size===item.options.length,'选项文字重复');
        assert(item.min===0&&item.max===item.options.length-1&&item.step===1,'选项范围须为0至选项数减1，步长为1');
      }else{
        assert(!Object.hasOwn(item,'options'),'只有选择控件允许选项');
        if(item.control==='toggle')assert(item.min===0&&item.max===1&&item.step===1,'开关范围须为0至1，步长为1');
        else draggable.add(item.id);
      }
      inputValue(item,item.initial);
    }
    for(const item of source.derived){fields(item,['id','expr']);id(item.id);assert(!names.has(item.id),'派生变量重复');expression(item.expr,names,meter);names.add(item.id);}
    if(Object.hasOwn(source,'textInputs')){
      list(source.textInputs,3,1);
      const ids=new Set(names);
      for(const input of source.textInputs){
        fields(input,['id','label']);id(input.id);text(input.label,160);
        assert(!ids.has(input.id),'文字问题标识与其他输入重复');ids.add(input.id);
      }
      config.textInputs=structuredClone(source.textInputs);
    }
    for(const item of source.readouts){fields(item,['label','expr','unit']);text(item.label,160);if(Object.hasOwn(item,'unit'))text(item.unit,40);expression(item.expr,names,meter);}
    for(const item of source.actions){
      fields(item,['label','set']);text(item.label,160);assert(object(item.set)&&Object.keys(item.set).length>0&&Object.keys(item.set).length<=16,'按钮赋值无效');
      for(const [key,expr] of Object.entries(item.set)){assert(writable.has(key),'按钮只能更新输入变量');expression(expr,names,meter);}
    }
    for(const item of source.scene){
      assert(['line','circle','rect','polygon','polyline','text'].includes(item.kind),'未知绘图指令');
      const allowed=['kind','tone','when',...(['polygon','polyline'].includes(item.kind)?['points']:['x','y']),
        ...(item.kind==='line'?['x2','y2']:[]),...(item.kind==='circle'?['r','drag']:[]),...(item.kind==='rect'?['width','height','drag']:[]),...(item.kind==='text'?['text']:[])];
      fields(item,allowed);
      if(Object.hasOwn(item,'when'))expression(item.when,names,meter);
      assert(['primary','muted','accent'].includes(item.tone??'primary'),'未知绘图色');
      if(['polygon','polyline'].includes(item.kind)){
        list(item.points,64,item.kind==='polygon'?3:2);item.points.forEach(point=>{list(point,2,2);point.forEach(expr=>expression(expr,names,meter));});
      }else{
        expression(item.x,names,meter);expression(item.y,names,meter);
        if(item.kind==='line'){expression(item.x2,names,meter);expression(item.y2,names,meter);}
        if(item.kind==='circle')expression(item.r,names,meter);
        if(item.kind==='rect'){expression(item.width,names,meter);expression(item.height,names,meter);}
        if(item.kind==='text')text(item.text,160);
      }
      if(Object.hasOwn(item,'drag')){
        fields(item.drag,['x','y']);assert(['circle','rect'].includes(item.kind)&&Object.keys(item.drag).length>0,'拖动绑定无效');
        for(const [axis,key] of Object.entries(item.drag)){id(key);assert(draggable.has(key)&&item[axis]===key,'拖动坐标须直接绑定连续数值输入变量');}
      }
    }
    for(const key of ['variables','derived','scene','readouts','actions'])config[key]=JSON.parse(JSON.stringify(source[key]));
    return config;
  }
  function checkedState(config,state,version){
    const value=state??{schemaVersion:1,contentVersion:version,values:Object.fromEntries(config.variables.map(item=>[item.id,item.initial]))};
    const stateFields=['schemaVersion','contentVersion','values'];
    if(config.textInputs){
      stateFields.push('textValues');
      if(state==null)value.textValues=Object.fromEntries(config.textInputs.map(item=>[item.id,'']));
    }
    fields(value,stateFields);assert(value.schemaVersion===1&&Number.isInteger(value.contentVersion)&&value.contentVersion===version,'状态版本已变化，请重新打开当前互动');
    assert(object(value.values)&&Object.keys(value.values).length===config.variables.length,'输入变量数量不符');
    config.variables.forEach(item=>inputValue(item,value.values[item.id]));
    if(config.textInputs){
      assert(object(value.textValues)&&Object.keys(value.textValues).length===config.textInputs.length,'文字回答数量不符');
      config.textInputs.forEach(item=>studentText(value.textValues[item.id]));
    }
    return JSON.parse(JSON.stringify(value));
  }
  function execute(config,state){
    const env=Object.assign(Object.create(null),state.values),meter={left:8192};
    const result={type:'generated_lab',schemaVersion:1,contentVersion:state.contentVersion,values:{...state.values},objective:config.objective,assumptions:config.assumptions,
      selectionLabels:Object.fromEntries(config.variables.filter(item=>item.control==='select').map(item=>[item.id,item.options[state.values[item.id]]])),
      derived:{},readouts:[],evaluationStatus:'ready',ruleSource:'ai_authored',resultSource:'interpreted_ai_rules',scoringEligible:false};
    if(config.textInputs)result.studentText=Object.fromEntries(config.textInputs.map(input=>[input.id,{label:input.label,text:state.textValues[input.id]}]));
    let scene=[];
    try{
      for(const item of config.derived){env[item.id]=evaluate(item.expr,env,meter);result.derived[item.id]=env[item.id];}
      result.readouts=config.readouts.map(item=>({label:item.label,value:evaluate(item.expr,env,meter),unit:item.unit??''}));
      scene=config.scene.map(item=>{
        if(Object.hasOwn(item,'when')&&evaluate(item.when,env,meter)===0)return null;
        const shape={...item};
        for(const key of ['x','y','x2','y2','r','width','height'])if(Object.hasOwn(item,key)){
          shape[key]=evaluate(item[key],env,meter);if(['r','width','height'].includes(key))assert(shape[key]>=0,'图形尺寸不能为负');
        }
        if(item.points)shape.points=item.points.map(point=>point.map(expr=>evaluate(expr,env,meter)));
        return shape;
      });
    }catch(error){result.evaluationStatus='error';result.error=error.message;result.derived={};result.readouts=[];scene=[];}
    return {result,scene,env};
  }
  function observe(source,state,version){const config=validate(source);return execute(config,checkedState(config,state,version)).result;}
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion??1;
    let state=checkedState(config,options.state,version),drag=null;
    const controller=new AbortController(),signal=controller.signal;
    const node=(tag,value,className)=>{const element=document.createElement(tag);if(value!==undefined)element.textContent=value;if(className)element.className=className;return element;};
    const frame=node('section',undefined,'il-lab generated-interaction');
    frame.append(node('p',config.objective,'gi-objective'));
    const diagram=document.createElementNS('http://www.w3.org/2000/svg','svg');diagram.setAttribute('viewBox','0 0 600 320');diagram.setAttribute('role','group');diagram.setAttribute('aria-label',config.objective);diagram.classList.add('gi-scene');
    if(config.scene.length)frame.append(diagram);
    const controls=node('div',undefined,'gi-controls'),inputs=new Map();
    const status=node('p',undefined,'gi-error');status.setAttribute('role','status');
    const readings=node('dl',undefined,'gi-readouts');
    const getState=()=>JSON.parse(JSON.stringify(state));
    function resizeText(){
      const width=diagram.getBoundingClientRect().width;if(!width)return;
      // 坐标保持AI原程序，窄屏文字至少14px，不随画布一起缩到不可读。
      const size=Math.max(16,14*600/width);
      diagram.querySelectorAll('text').forEach(item=>{item.style.fontSize=size+'px';});
    }
    function update(){
      const {result,scene}=execute(config,state);status.textContent=result.error??'';status.hidden=!result.error;
      for(const [key,input] of inputs){
        if(input.type==='checkbox')input.checked=state.values[key]===1;
        else if(input.tagName==='SELECT'||document.activeElement!==input)input.value=String(state.values[key]);
      }
      readings.replaceChildren();
      for(const item of result.readouts){readings.append(node('dt',item.label),node('dd',Number(item.value.toPrecision(7)).toString()+(item.unit?' '+item.unit:'')));}
      diagram.replaceChildren();
      scene.forEach((item,index)=>{
        // 保留隐藏条目的索引，拖动始终绑定保存程序中的原图形。
        if(!item)return;
        const shape=document.createElementNS('http://www.w3.org/2000/svg',item.kind);
        shape.classList.add('gi-shape','gi-'+(item.tone??'primary'));
        for(const key of ['x','y','x2','y2','r','width','height'])if(Object.hasOwn(item,key)){
          const attribute=['x','y'].includes(key)?(item.kind==='circle'?'c'+key:item.kind==='line'?key+'1':key):key;
          shape.setAttribute(attribute,String(item[key]));
        }
        if(item.points)shape.setAttribute('points',item.points.map(point=>point.join(',')).join(' '));
        if(item.kind==='text')shape.textContent=item.text;
        if(item.drag){
          shape.dataset.giIndex=String(index);shape.setAttribute('tabindex','0');shape.setAttribute('role','button');
          const labels=Object.values(item.drag).map(key=>config.variables.find(variable=>variable.id===key).label);
          shape.setAttribute('aria-label','拖动 '+labels.join('、')+'，也可用方向键');shape.classList.add('gi-draggable');
        }
        diagram.append(shape);
      });
      if(drag&&!scene.some(item=>item&&item.drag===drag))drag=null;
      resizeText();
    }
    function change(values,detail){
      try{const candidate=checkedState(config,{...state,values:{...state.values,...values}},version);state=candidate;update();options.onChange?.(getState(),detail);return true;}
      catch(error){status.textContent=error.message;status.hidden=false;return false;}
    }
    for(const variable of config.variables){
      if(variable.control==='hidden')continue;
      const label=node('label',undefined,'gi-control'),caption=node('span',variable.label),input=node(variable.control==='select'?'select':'input');
      if(variable.control==='select')variable.options.forEach((value,index)=>{const option=node('option',value);option.value=String(index);input.append(option);});
      else if(variable.control==='toggle'){input.type='checkbox';input.checked=state.values[variable.id]===1;label.classList.add('gi-toggle');}
      else{input.type=variable.control;input.min=String(variable.min);input.max=String(variable.max);input.step=String(variable.step);}
      input.value=String(state.values[variable.id]);
      if(variable.control==='toggle')label.append(input,caption);else label.append(caption,input);
      controls.append(label);inputs.set(variable.id,input);
      input.addEventListener('input',()=>{
        if(variable.control==='toggle'){change({[variable.id]:Number(input.checked)});return;}
        if(input.value.trim()===''){status.textContent='请填写范围内的数值，已保留上一次有效操作。';status.hidden=false;return;}
        change({[variable.id]:Number(input.value)});
      },{signal});
    }
    if(controls.childElementCount)frame.append(controls);
    if(config.readouts.length)frame.append(readings);
    frame.append(status);
    let saveText=()=>true;
    if(config.textInputs){
      const answers=node('div',undefined,'gi-text-inputs'),fields=new Map();
      const save=node('button','保存回答','dc-button');save.type='button';save.disabled=true;
      const message=node('span',undefined,'gi-text-status');message.setAttribute('role','status');
      // 本窗口保留仍在编辑的内容。正式记录时仍沿用回答的字节限制。
      const canKeepDraft=value=>typeof value==='string'&&value.length<=4096;
      const textValuesFromFields=()=>Object.fromEntries([...fields].map(([key,input])=>[key,input.value]));
      let editRevision=0,saveFailed=false;
      for(const question of config.textInputs){
        const label=node('label',undefined,'gi-control'),input=node('textarea');
        const saved=state.textValues[question.id],draft=options.textDraft?.[question.id];
        input.rows=3;input.value=saved;
        if(draft?.saved===saved&&canKeepDraft(draft.value)&&draft.value!==saved){
          input.value=draft.value;save.disabled=false;message.textContent='已恢复未保存的回答';
        }
        label.append(node('span',question.label),input);answers.append(label);fields.set(question.id,input);
        input.addEventListener('input',()=>{
          editRevision++;
          const changed=Object.entries(textValuesFromFields()).filter(([key,value])=>value!==state.textValues[key]);
          const drafts=changed.filter(([,value])=>canKeepDraft(value));
          options.onTextDraft?.(drafts.length?Object.fromEntries(drafts.map(([key,value])=>[key,{saved:state.textValues[key],value}])):null);
          save.disabled=changed.length===0&&!saveFailed;message.textContent='';message.classList.remove('gi-error');
        },{signal});
      }
      saveText=()=>{
        const textValues=textValuesFromFields();
        try{
          const candidate=checkedState(config,{...state,textValues},version);
          if(Object.keys(textValues).some(key=>textValues[key]!==state.textValues[key])){
            state=candidate;options.onChange?.(getState());message.textContent='';
          }
          options.onTextDraft?.(null);
          save.disabled=true;
          message.classList.remove('gi-error');
          return true;
        }catch(error){message.classList.add('gi-error');message.textContent=error.message;return false;}
      };
      save.addEventListener('click',async()=>{
        if(!saveText())return;
        if(!options.onSaveText){message.textContent='已记录回答';return;}
        const revision=editRevision;
        message.textContent='正在保存回答…';
        try{
          await options.onSaveText();
          if(signal.aborted||revision!==editRevision)return;
          saveFailed=false;message.textContent='已保存回答';
        }catch(error){
          if(signal.aborted||revision!==editRevision)return;
          saveFailed=true;save.disabled=false;
          message.classList.add('gi-error');message.textContent='回答暂未确认保存。'+error.message;
        }
      },{signal});
      const footer=node('div',undefined,'gi-text-footer');footer.append(save,message);answers.append(footer);frame.append(answers);
    }
    frame.append(node('p',config.assumptions,'gi-assumptions'));
    frame.append(node('p','AI生成的探索规则，尚未独立核验；本次操作不计成绩。','gi-provenance'));
    const actions=node('div',undefined,'gi-actions');
    for(const action of config.actions){
      const button=node('button',action.label,'dc-button');button.type='button';
      button.addEventListener('click',()=>{
        try{
          const {result,env}=execute(config,state);assert(result.evaluationStatus==='ready','请先修复当前生成规则');
          const meter={left:4096},changes={};for(const [key,expr] of Object.entries(action.set))changes[key]=evaluate(expr,env,meter);
          change(changes);
        }catch(error){status.textContent=error.message;status.hidden=false;}
      },{signal});actions.append(button);
    }
    if(config.variables.length){
      const reset=node('button',config.textInputs?'重置参数':'重置探索','dc-button');reset.type='button';reset.addEventListener('click',()=>change(Object.fromEntries(config.variables.map(item=>[item.id,item.initial])),{kind:'reset'}),{signal});actions.append(reset);
    }
    if(options.onExplain){
      const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';
      explain.addEventListener('click',async()=>{if(!saveText())return;explain.disabled=true;try{await options.onExplain(getState());}catch(error){status.textContent='解释请求未完成：'+error.message;status.hidden=false;}finally{explain.disabled=false;}},{signal});actions.append(explain);
    }
    diagram.addEventListener('pointerdown',event=>{
      const index=event.target.dataset.giIndex;if(index===undefined||event.button!==0)return;
      drag=config.scene[Number(index)].drag;diagram.setPointerCapture(event.pointerId);event.preventDefault();
    },{signal});
    diagram.addEventListener('pointermove',event=>{
      if(!drag)return;
      // 使用实际SVG坐标变换，保留等比例留白，不能按容器宽高直接换算。
      const matrix=diagram.getScreenCTM();if(!matrix)return;
      const point=diagram.createSVGPoint();point.x=event.clientX;point.y=event.clientY;const local=point.matrixTransform(matrix.inverse()),patch={};
      for(const [axis,key] of Object.entries(drag)){const variable=config.variables.find(item=>item.id===key);patch[key]=Math.max(variable.min,Math.min(variable.max,local[axis]));}
      change(patch);
    },{signal});
    for(const type of ['pointerup','pointercancel','lostpointercapture'])diagram.addEventListener(type,()=>{drag=null;},{signal});
    diagram.addEventListener('keydown',event=>{
      const index=event.target.dataset.giIndex;if(index===undefined||!['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(event.key))return;
      const binding=config.scene[Number(index)].drag,axis=['ArrowLeft','ArrowRight'].includes(event.key)?'x':'y',key=binding[axis];if(!key)return;
      event.preventDefault();const variable=config.variables.find(item=>item.id===key),direction=['ArrowLeft','ArrowUp'].includes(event.key)?-1:1;
      if(change({[key]:Math.max(variable.min,Math.min(variable.max,state.values[key]+variable.step*direction))}))diagram.querySelector('[data-gi-index="'+index+'"]')?.focus();
    },{signal});
    if(actions.childElementCount)frame.append(actions);
    host.append(frame);update();
    const resizeObserver=typeof ResizeObserver==='function'?new ResizeObserver(resizeText):null;
    if(config.scene.length)resizeObserver?.observe(diagram);
    return {getState,commitText:saveText,destroy(){controller.abort();resizeObserver?.disconnect();drag=null;frame.remove();}};
  }
  return Object.freeze({validate,checkedState,observe,execute,mount});
});
