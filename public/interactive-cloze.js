/* 绑定原文的选词和理由；公开配置无标准答案，填满不代表正确或掌握。 */
(function(root,factory){
  const example=typeof module==='object'&&module.exports?require('./cloze-example-data.js'):root.GangyiClozeExample;
  const api=factory(example);if(typeof module==='object'&&module.exports)module.exports=api;else root.GangyiInteractiveCloze=api;
})(typeof globalThis==='object'?globalThis:this,function(example){
  'use strict';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback,encoder=new TextEncoder();
  const forbidden=['answer','answers','correctAnswer','correctAnswers','solution','solutions','score','expectedChoices','correctOptionIds','assessmentCriteria','expectedResponses','correctResponses','acceptedAnswers'];
  function integer(value,min,max){if(typeof value!=='number'||!Number.isInteger(value)||value<min||value>max)throw new Error('空位索引和版本须为范围内整数。');return value;}
  function text(value,max,empty=false){
    if(typeof value!=='string'||(!empty&&!value)||encoder.encode(value).length>max||/[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]/.test(value))throw new Error('原文、词语或理由为空、过长或含控制字符。');
    for(const character of value){const point=character.codePointAt(0);if(point>=0xd800&&point<=0xdfff)throw new Error('文字包含不完整的Unicode字符。');}
    return value;
  }
  function optionId(value){text(value,48);if(!/^[A-Za-z0-9_-]+$/.test(value))throw new Error('词项标识无效。');return value;}
  function entryText(value){text(value,120,true);if(/[\t\r\n\u0085\u2028\u2029]/u.test(value))throw new Error('每空填写须为单行文字，不能含换行或制表符。');return value;}
  // 与服务端的Unicode17单行空格表一致；不使用trim改写学生原始文字。
  const entryFilled=value=>value!==null&&/[^ \u00a0\u1680\u2000-\u200a\u202f\u205f\u3000]/u.test(value);
  function optionList(bank,maximum){
    if(!Array.isArray(bank)||bank.length<2||bank.length>maximum)throw new Error('候选词数量不符合当前模式范围。');
    const ids=new Set(),texts=new Set();return bank.map(option=>{
      if(!option||Array.isArray(option)||Object.keys(option).length!==2||!Object.hasOwn(option,'id')||!Object.hasOwn(option,'text'))throw new Error('词项只接受标识和文字，不能带正确性字段。');
      const id=optionId(option.id),value=text(option.text,120);
      if(ids.has(id)||texts.has(value)||/^[ \t\r\n]|[ \t\r\n]$|[\x00-\x1f]/.test(value))throw new Error('同一候选组的词项重复或含首尾空白、控制字符。');
      ids.add(id);texts.add(value);return {id,text:value};
    });
  }
  const bankFor=(config,index)=>config.mode==='multiple_choice'?config.gapOptions[index]:config.options;
  function validate(source){
    if(!source||Array.isArray(source)||source.type!=='cloze_lab'||own(source,'schemaVersion',1)!==1)throw new Error('完形组件类型或版本无效。');
    if(forbidden.some(key=>Object.hasOwn(source,key)))throw new Error('公开完形配置不能携带标准答案或评分字段。');
    const datasetId=own(source,'datasetId',example.id),course=datasetId==='course_cloze';
    if(!course&&datasetId!==example.id)throw new Error('完形资料集未注册。');
    const mode=own(source,'mode','word_bank'),independent=mode==='multiple_choice',freeText=mode==='free_text';
    if(!['word_bank','multiple_choice','free_text'].includes(mode))throw new Error('完形填写模式未注册。');
    if(freeText&&(!course||['options','gapOptions','allowReuse'].some(key=>Object.hasOwn(source,key))))throw new Error('自由填写须使用课程原文，不能混入候选词或复用设置。');
    if(independent&&(!course||Object.hasOwn(source,'options')||Object.hasOwn(source,'allowReuse')))throw new Error('逐空独立选项须使用课程材料，不能混入共享词库或复用设置。');
    if(!independent&&Object.hasOwn(source,'gapOptions'))throw new Error('共享词库不能混入逐空选项。');
    const supplied=own(source,'fragments',course?null:example.fragments);
    if(!Array.isArray(supplied)||supplied.length<2||supplied.length>21)throw new Error('完形须有2至21个原文片段，空位位于相邻片段之间。');
    const fragments=supplied.map(value=>text(value,800,true)),total=fragments.reduce((sum,value)=>sum+encoder.encode(value).length,0);
    if(!total||total>16000)throw new Error('原文总长度为空或超过范围。');
    let options=[],gapOptions=[];
    if(independent){
      const groups=own(source,'gapOptions',null);
      if(!Array.isArray(groups)||groups.length!==fragments.length-1)throw new Error('每个空位须有一组独立候选词。');
      gapOptions=groups.map(bank=>optionList(bank,6));
    }else if(!freeText)options=optionList(own(source,'options',course?null:example.options),24);
    const allowReuse=own(source,'allowReuse',false);
    if(!independent&&!freeText&&(typeof allowReuse!=='boolean'||!allowReuse&&options.length<fragments.length-1))throw new Error('重复使用设置无效或不重复词库无法覆盖空位。');
    const sourceLabel=text(own(source,'sourceLabel',course?null:example.sourceLabel),240),sourceUrl=own(source,'sourceUrl',null),referenceUrl=course?null:example.referenceUrl;
    if(sourceUrl!==null){text(sourceUrl,2048);if(sourceUrl.length<9||!sourceUrl.startsWith('https://')||sourceUrl.includes(' ')||sourceUrl.includes(String.fromCharCode(92))||/[\x00-\x1f]/.test(sourceUrl))throw new Error('材料链接须为HTTPS链接。');}
    if(own(source,'referenceUrl',referenceUrl)!==referenceUrl)throw new Error('不能冒用示例语法参考。');
    if(!course&&(JSON.stringify(fragments)!==JSON.stringify(example.fragments)||JSON.stringify(options)!==JSON.stringify(example.options)||sourceLabel!==example.sourceLabel||sourceUrl!==null))throw new Error('课程材料须显式使用course_cloze，不能冒充自编示例。');
    return {type:'cloze_lab',schemaVersion:1,datasetId,mode,fragments,...(independent?{gapOptions}:freeText?{}:{options,allowReuse}),sourceLabel,sourceUrl,referenceUrl};
  }
  function checkedState(source,state,version){
    const config=validate(source),count=config.fragments.length-1;
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==5||state.schemaVersion!==1||state.contentVersion!==version||
      !Array.isArray(state.choices)||state.choices.length!==count||!Array.isArray(state.reasons)||state.reasons.length!==count)throw new Error('完形状态缺失、过期或包含额外原文、结果、分数。');
    const used=new Set(),choices=state.choices.map((value,index)=>{
      if(value===null)return null;if(config.mode==='free_text')return entryText(value);const id=optionId(value);
      if(!bankFor(config,index).some(option=>option.id===id))throw new Error('选择不属于当前空位的固定候选。');
      if(config.mode==='word_bank'&&!config.allowReuse&&used.has(id))throw new Error('当前词库每项最多使用一次。');used.add(id);return id;
    });
    return {schemaVersion:1,contentVersion:version,choices,reasons:state.reasons.map(value=>text(value,480,true)),focusedGap:integer(state.focusedGap,0,count-1)};
  }
  function calculate(source,input,version){
    const config=validate(source),state=checkedState(config,input,version);
    const freeText=config.mode==='free_text';
    const gaps=state.choices.map((id,index)=>freeText?{gapIndex:index,enteredText:id,reason:state.reasons[index],status:entryFilled(id)?'filled_unassessed':'unfilled'}:
      {gapIndex:index,optionId:id,selectedText:id===null?null:bankFor(config,index).find(option=>option.id===id).text,reason:state.reasons[index],status:id===null?'unselected':'selected_unassessed'});
    const filledCount=state.choices.filter(value=>freeText?entryFilled(value):value!==null).length;
    return {...state,datasetId:config.datasetId,mode:config.mode,sourceFragments:[...config.fragments],
      ...(config.mode==='multiple_choice'?{gapOptions:config.gapOptions.map(bank=>bank.map(option=>({...option})))}:freeText?{}:{wordBank:config.options.map(option=>({...option})),allowReuse:config.allowReuse}),gaps,
      passageWithChoices:gaps.reduce((passage,gap,index)=>passage+((freeText?gap.enteredText:gap.selectedText)??(freeText?'[未填写]':'[未选择]'))+config.fragments[index+1],config.fragments[0]),
      filledCount,gapCount:gaps.length,allFilled:filledCount===gaps.length,correctness:null,reasonSource:'student_explanation_unverified',sourceLabel:config.sourceLabel,sourceUrl:config.sourceUrl,referenceUrl:config.referenceUrl,
      dataKind:config.datasetId==='course_cloze'?'course_provided_text_not_verified':'self_authored_teaching_example',kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:freeText?'program_bound_text_and_student_entries':'program_bound_text_and_selections'};
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion,count=config.fragments.length-1;
    const freeText=config.mode==='free_text',invalidEntries=new Set();let explainButton=null;
    const initial=()=>({schemaVersion:1,contentVersion:version,choices:Array(count).fill(null),reasons:Array(count).fill(''),focusedGap:0});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController(),fields=[];
    const node=(tag,text='',className='')=>{const value=doc.createElement(tag);value.textContent=text;value.className=className;return value;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='cloze_lab';frame.dataset.clozeMode=config.mode;
    frame.append(node('p',freeText?'阅读空位前后文，填写单词或短语并说明理由。填满后仍需结合语境讨论，组件不自动判定正误。':'阅读空位前后文，再选择词语并说明理由。填满后仍需结合语境讨论，组件不自动判定正误。','il-instruction'),
      node('p',freeText?'按你的想法填写，大小写和空格会保留。这里只记录尝试，不自动改词或拼写。':config.mode==='multiple_choice'?'每个空位有自己的候选项；不同空位的选择互不占用。':config.allowReuse?'词库中的词语可以重复使用。':'词库中的每个词项最多使用一次；需要调整时可先清空某个空位。','il-note'));
    const passage=node('div','','il-cloze-passage');passage.lang='en';
    const note=node('p','','il-note');note.setAttribute('role','status');
    config.fragments.forEach((fragment,index)=>{
      passage.append(doc.createTextNode(fragment));if(index===count)return;
      const gap=node('span','','il-cloze-gap'),label=node('span',String(index+1)),field=node(freeText?'input':'select');field.setAttribute('aria-label',`第${index+1}空`);
      if(freeText){field.type='text';field.autocomplete='off';field.spellcheck=false;field.setAttribute('autocapitalize','off');field.placeholder='填写词语';}
      else{
        const empty=node('option','请选择');empty.value='';field.append(empty);
        for(const option of bankFor(config,index)){const item=node('option',option.text);item.value=option.id;item.title=option.text;field.append(item);}
      }
      listen(field,'focus',()=>{if(state.focusedGap!==index){state.focusedGap=index;changed();}});
      let composing=false;
      const accept=()=>{
        if(composing)return;
        const value=field.value||null;
        if(state.choices[index]===value&&state.focusedGap===index&&!invalidEntries.has(index))return;
        try{
          const next={...state,choices:[...state.choices],focusedGap:index};next.choices[index]=value;state=checkedState(config,next,version);
          invalidEntries.delete(index);field.removeAttribute('aria-invalid');note.textContent=invalidEntries.size?'请先修正其他空位中超出范围的填写。':'';
          if(explainButton)explainButton.disabled=invalidEntries.size>0;changed();
        }catch(error){
          if(freeText){invalidEntries.add(index);field.setAttribute('aria-invalid','true');note.textContent=`第${index+1}空的内容太长或包含不支持的字符，请缩短；本次输入暂未应用，上次有效内容保留。`;if(explainButton)explainButton.disabled=true;}
          else{note.textContent=error.message;update();}
        }
      };
      if(freeText){listen(field,'input',accept);listen(field,'compositionstart',()=>{composing=true;});listen(field,'compositionend',()=>{composing=false;accept();});}
      else listen(field,'change',accept);
      fields.push(field);gap.append(label,field);passage.append(gap);
    });
    const preview=node('details'),summary=node('summary',freeText?'查看带有当前有效填写的全文':'查看带有当前选择的全文'),previewText=node('p');previewText.lang='en';previewText.style.whiteSpace='pre-wrap';preview.append(summary,previewText);
    frame.append(passage,preview);
    const controls=node('div','','il-lab-controls'),focusLabel=node('label','说明哪个空','il-lab-control'),focus=node('select');focus.setAttribute('aria-label','说明哪个空');
    for(let index=0;index<count;index++){const option=node('option',`第${index+1}空`);option.value=String(index);focus.append(option);}focusLabel.append(focus);controls.append(focusLabel);frame.append(controls);
    const reasonLabel=node('label','','il-cloze-reason'),reasonTitle=node('span'),reason=node('textarea');reason.rows=3;reason.placeholder='结合上下文，说说你的想法（可不填）';reasonLabel.append(reasonTitle,reason);frame.append(reasonLabel);
    listen(focus,'change',()=>{state.focusedGap=integer(Number(focus.value),0,count-1);changed();});
    listen(reason,'input',()=>{try{const value=text(reason.value,480,true);state.reasons[state.focusedGap]=value;note.textContent=invalidEntries.size?'请先修正空位中超出范围的填写。':'';changed();}catch(_){note.textContent='理由太长或含不支持的字符，请缩短后再保存；之前的有效内容保留。';}});
    const result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');frame.append(result,
      node('p',`${config.sourceLabel}${config.datasetId==='course_cloze'?' · 本课提供的材料，尚未自动核验来源。':' · 句子为自编讨论示例，参考链接不是这段例文的出处。'}`,'il-note'));
    function link(label,url){const value=node('a',label);value.href=url;value.target='_blank';value.rel='noopener noreferrer';return value;}
    if(config.sourceUrl)frame.append(link('查看材料来源',config.sourceUrl));
    if(config.referenceUrl)frame.append(link('连词用法参考',config.referenceUrl));
    frame.append(node('p',freeText?'你的填写和理由会作为课堂讨论材料保存。填满空位不代表答对；理由是你的解释，仍需老师核对。此处不自动评分，也不提供听力或发音判断。':'你的选择和理由会作为课堂讨论材料保存。选满空位不代表答对；理由是你的解释，仍需老师核对。此处不自动评分，也不提供听力或发音判断。','il-note'),note);
    note.textContent=invalid?'旧草稿与本课版本不符，已重新开始。':restored?(freeText?'已恢复上次填写和理由。':'已恢复上次选择和理由。'):'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';
    listen(reset,'click',()=>{state=initial();invalidEntries.clear();fields.forEach(field=>field.removeAttribute('aria-invalid'));if(explainButton)explainButton.disabled=false;reason.value='';note.textContent=freeText?'已清空本次填写和理由。':'已清空本次选择和理由。';changed('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button',freeText?'请老师讨论当前填写':'请老师讨论当前选择','dc-button');explainButton=explain;explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(getState());}catch(_){note.textContent='讨论请求未完成，可以稍后重试。';}finally{explain.disabled=invalidEntries.size>0;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    function changed(kind='change'){update();options.onChange?.(checkedState(config,state,version),{kind});}
    function update(){
      fields.forEach((field,index)=>{
        if(freeText){const value=state.choices[index]??'';if(!invalidEntries.has(index)&&doc.activeElement!==field&&field.value!==value)field.value=value;field.title=value||'尚未填写';return;}
        field.value=state.choices[index]??'';field.title=state.choices[index]===null?'尚未选择':bankFor(config,index).find(option=>option.id===state.choices[index]).text;
        for(const option of field.options)option.disabled=!!option.value&&config.mode==='word_bank'&&!config.allowReuse&&state.choices.some((id,i)=>i!==index&&id===option.value);});
      focus.value=String(state.focusedGap);const label=`解释第${state.focusedGap+1}空的${freeText?'填写':'选择'}（可不填）`;reasonTitle.textContent=label;reason.setAttribute('aria-label',label);
      if(doc.activeElement!==reason)reason.value=state.reasons[state.focusedGap];
      previewText.textContent=calculate(config,state,version).passageWithChoices;
      const filled=state.choices.filter(value=>freeText?entryFilled(value):value!==null).length,text=`已${freeText?'填写':'选择'} ${filled}/${count} 空，尚未作正确性评价。`;if(result.textContent!==text)result.textContent=text;
    }
    function getState(){if(invalidEntries.size)throw new Error('请先修正超出范围的填写内容。');return checkedState(config,state,version);}
    update();return {getState,destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,mount});
});
