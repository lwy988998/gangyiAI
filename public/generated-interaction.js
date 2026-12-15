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
  // 只给能与原生选项逐一核对的横向时间轴加交互，其他图仍按原课件渲染。
  function timelineChoices(config){
    const [variable]=config.variables;
    if(config.variables.length!==1||variable.control!=='select'||variable.options.length>8)return null;
    const normalize=value=>value.replace(/[\s年—–\-~至]/g,'');
    const keys=variable.options.map(normalize);
    if(!keys.every(key=>/\d{3,4}/.test(key))||new Set(keys).size!==keys.length)return null;
    const fixed=config.scene.filter(item=>!item.drag&&item.when===undefined&&Number.isFinite(item.x)&&Number.isFinite(item.y));
    const labels=keys.map(key=>fixed.filter(item=>item.kind==='text'&&normalize(item.text)===key));
    if(labels.some(matches=>matches.length!==1))return null;
    const points=fixed.filter(item=>item.kind==='circle');
    const xs=[...new Set(points.map(item=>item.x))].sort((a,b)=>a-b);
    if(xs.length!==keys.length||new Set(points.map(item=>item.y)).size!==1)return null;
    if(xs.some((x,i)=>i>0&&(x-xs[i-1]<40||labels[i][0].x<=labels[i-1][0].x)))return null;
    return {variable,xs,y:points[0].y,labels:labels.map(([label])=>config.scene.indexOf(label))};
  }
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
    const timeline=timelineChoices(config);
    if(timeline){
      frame.classList.add('gi-timeline');
      readings.setAttribute('aria-live','polite');
      const hint=node('span','点击年份或用左右键切换','gi-choice-hint');
      hint.setAttribute('aria-hidden','true');
      frame.querySelector('.gi-objective').append(hint);
      function selectNode(event){
        const target=event.target.closest('[data-gi-choice]');
        if(!target||event.altKey||event.ctrlKey||event.metaKey)return;
        let index=Number(target.dataset.giChoice);
        if(event.type==='keydown'){
          const last=timeline.xs.length-1;
          if(event.key==='ArrowLeft')index=Math.max(0,index-1);
          else if(event.key==='ArrowRight')index=Math.min(last,index+1);
          else if(event.key==='Home')index=0;
          else if(event.key==='End')index=last;
          else if(!['Enter',' '].includes(event.key))return;
          event.preventDefault();
        }
        const key=timeline.variable.id;
        if(state.values[key]!==index&&!change({[key]:index}))return;
        diagram.querySelector('.gi-choice-target[data-gi-choice="'+index+'"]')?.focus({preventScroll:true});
      }
      diagram.addEventListener('click',selectNode,{signal});
      diagram.addEventListener('keydown',selectNode,{signal});
    }
    function measureBox(node){
      try{return node.getBBox();}catch(_){return null;}
    }
    function applyTextLines(node,lines,xPos,yPos,lineHeight){
      node.setAttribute('x',String(xPos));
      node.setAttribute('y',String(yPos));
      if(lines.length<=1){
        node.textContent=lines[0]??'';
        return;
      }
      node.replaceChildren();
      lines.forEach((line,idx)=>{
        const tspan=document.createElementNS('http://www.w3.org/2000/svg','tspan');
        tspan.setAttribute('x',String(xPos));
        tspan.setAttribute('dy',idx===0?'0':String(lineHeight));
        tspan.textContent=line;
        node.append(tspan);
      });
    }
    function shiftTextX(node,xPos){
      node.setAttribute('x',String(xPos));
      node.querySelectorAll('tspan').forEach(sp=>{sp.setAttribute('x',String(xPos));});
    }
    function wrapTextToWidth(raw,maxW,fontSizePx){
      const estCharW=ch=>/[\u3000-\u9fff\uff00-\uffef]/.test(ch)?fontSizePx*1.02:fontSizePx*0.58;
      const estWidth=str=>[...str].reduce((sum,ch)=>sum+estCharW(ch),0);
      if(estWidth(raw)<=maxW)return [raw];
      const tokens=raw.trim().split(/\s+/).filter(Boolean);
      const lines=[];
      const pushBroken=tok=>{
        let cur='',curW=0;
        for(const ch of tok){
          const w=estCharW(ch);
          if(cur&&curW+w>maxW&&lines.length<2){lines.push(cur);cur=ch;curW=w;}
          else{cur+=ch;curW+=w;}
        }
        if(cur)lines.push(cur);
      };
      if(tokens.length>1){
        let line='';
        for(const tok of tokens){
          if(!line){
            if(estWidth(tok)>maxW&&lines.length<2){pushBroken(tok);line=lines.pop()||'';}
            else line=tok;
          }else if(estWidth(line+' '+tok)<=maxW||lines.length>=2){
            line+=' '+tok;
          }else{
            lines.push(line);
            if(estWidth(tok)>maxW&&lines.length<2){pushBroken(tok);line=lines.pop()||'';}
            else line=tok;
          }
        }
        if(line)lines.push(line);
      }else{
        pushBroken(raw);
      }
      return lines.slice(0,3);
    }
    function resizeText(){
      const width=diagram.getBoundingClientRect().width;if(!width)return;
      diagram.setAttribute('viewBox','0 0 600 320');
      const ctm=diagram.getScreenCTM?.();
      const scale=(ctm&&ctm.a>0)?ctm.a:(width/600);
      const size=Math.max(14.5,Math.ceil((14.2/Math.max(0.1,scale))*10)/10);
      const lineHeight=Math.round(size*1.25*10)/10;
      const entries=[...diagram.querySelectorAll('text')].map(el=>{
        const raw=el.dataset.giRawText??el.textContent??'';
        const baseX=Number(el.dataset.giBaseX??el.getAttribute('x')??0);
        const baseY=Number(el.dataset.giBaseY??el.getAttribute('y')??0);
        el.style.fontSize=size+'px';
        applyTextLines(el,[raw],baseX,baseY,lineHeight);
        return {el,raw,baseX,baseY,curX:baseX,curY:baseY,box:measureBox(el),wrapped:false};
      });
      if(!entries.length)return;
      const sortedForRow=[...entries].sort((a,b)=>a.baseY-b.baseY||a.baseX-b.baseX);
      const rows=[];
      for(const entry of sortedForRow){
        const lastRow=rows.at(-1);
        if(lastRow&&Math.abs(entry.baseY-lastRow[0].baseY)<=size*1.15)lastRow.push(entry);
        else rows.push([entry]);
      }
      for(const row of rows){
        row.sort((a,b)=>a.baseX-b.baseX);
        const crowded=row.some((entry,i)=>{
          if(!entry.box)return false;
          if(entry.box.x+entry.box.width>594)return true;
          const next=row[i+1];
          return Boolean(next?.box&&entry.box.x+entry.box.width+8>next.box.x);
        });
        if(crowded){
          for(let i=0;i<row.length;i++){
            const entry=row[i];
            if(!entry.box)continue;
            const limitX=i<row.length-1?row[i+1].baseX-10:592;
            const slotW=Math.max(60,limitX-entry.baseX);
            if(entry.box.width>slotW||entry.box.x+entry.box.width>594){
              const lines=wrapTextToWidth(entry.raw,slotW,size);
              if(lines.length>1){
                applyTextLines(entry.el,lines,entry.curX,entry.curY,lineHeight);
                entry.wrapped=true;
                entry.box=measureBox(entry.el);
              }
            }
          }
        }
      }
      for(const entry of entries){
        entry.box=measureBox(entry.el);
        if(!entry.box)continue;
        if(entry.box.x+entry.box.width>594){
          if(!entry.wrapped){
            const avail=Math.max(64,594-entry.curX);
            const lines=wrapTextToWidth(entry.raw,avail,size);
            if(lines.length>1){
              applyTextLines(entry.el,lines,entry.curX,entry.curY,lineHeight);
              entry.wrapped=true;
              entry.box=measureBox(entry.el);
            }
          }
          if(entry.box&&entry.box.x+entry.box.width>594){
            entry.curX=Math.max(6,Math.floor(594-entry.box.width));
            shiftTextX(entry.el,entry.curX);
            entry.box=measureBox(entry.el);
          }
        }
        if(entry.box&&entry.box.x<6){
          entry.curX=6;
          shiftTextX(entry.el,entry.curX);
          entry.box=measureBox(entry.el);
        }
      }
      const order=[...entries].sort((a,b)=>a.baseY-b.baseY||a.curX-b.curX);
      const placed=[];
      const padX=8,padY=4;
      for(const entry of order){
        for(let iter=0;iter<12;iter++){
          const b=measureBox(entry.el);
          if(!b)break;
          const hit=placed.find(p=>!(b.x+b.width+padX<=p.x||p.right+padX<=b.x||b.y+b.height+padY<=p.y||p.bottom+padY<=b.y));
          if(!hit){
            placed.push({x:b.x,y:b.y,right:b.x+b.width,bottom:b.y+b.height});
            break;
          }
          const stepY=Math.max(Math.ceil(size*0.9),Math.ceil((hit.bottom+padY+2)-b.y));
          entry.curY+=stepY;
          entry.el.setAttribute('y',String(entry.curY));
        }
      }
      const maxBottom=Math.max(320,...placed.map(p=>Math.ceil(p.bottom+14)));
      if(maxBottom>320)diagram.setAttribute('viewBox','0 0 600 '+maxBottom);
    }
    function update(){
      const {result,scene}=execute(config,state);status.textContent=result.error??'';status.hidden=!result.error;
      for(const [key,input] of inputs){
        if(input.type==='checkbox')input.checked=state.values[key]===1;
        else if(input.tagName==='SELECT'||document.activeElement!==input)input.value=String(state.values[key]);
      }
      readings.replaceChildren();
      const selected=timeline ? state.values[timeline.variable.id] : null;
      for(const item of result.readouts){
        const isPosition=timeline&&!item.unit&&/^(当前)?节点序号$/.test(item.label)&&item.value===selected;
        const value=isPosition ? (selected+1)+' / '+timeline.xs.length :
          Number(item.value.toPrecision(7)).toString()+(item.unit?' '+item.unit:'');
        readings.append(node('dt',isPosition?'当前进度':item.label),node('dd',value));
      }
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
        if(item.kind==='text'){
          shape.dataset.giBaseX=String(item.x);
          shape.dataset.giBaseY=String(item.y);
          shape.dataset.giRawText=item.text;
          shape.textContent=item.text;
        }
        if(item.drag){
          shape.dataset.giIndex=String(index);shape.setAttribute('tabindex','0');shape.setAttribute('role','button');
          const labels=Object.values(item.drag).map(key=>config.variables.find(variable=>variable.id===key).label);
          shape.setAttribute('aria-label','拖动 '+labels.join('、')+'，也可用方向键');shape.classList.add('gi-draggable');
        }
        if(timeline){
          const choice=item.kind==='circle'&&item.y===timeline.y ? timeline.xs.indexOf(item.x) : timeline.labels.indexOf(index);
          if(choice>=0){
            shape.dataset.giChoice=String(choice);
            shape.classList.toggle('is-selected',choice===selected);
          }
        }
        diagram.append(shape);
      });
      if(timeline&&!result.error){
        timeline.xs.forEach((x,i)=>{
          const hit=document.createElementNS('http://www.w3.org/2000/svg','circle');
          hit.classList.add('gi-choice-target');
          hit.dataset.giChoice=String(i);
          hit.setAttribute('cx',String(x));
          hit.setAttribute('cy',String(timeline.y));
          hit.setAttribute('r','18');
          hit.setAttribute('role','button');
          hit.setAttribute('tabindex',i===selected?'0':'-1');
          hit.setAttribute('aria-label',timeline.variable.options[i]+'，左右键切换');
          hit.setAttribute('aria-pressed',String(i===selected));
          diagram.append(hit);
        });
      }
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
    const panel=timeline ? node('div',undefined,'gi-choice-panel') : frame;
    if(timeline)frame.append(panel);
    if(controls.childElementCount)panel.append(controls);
    if(config.readouts.length)panel.append(readings);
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
