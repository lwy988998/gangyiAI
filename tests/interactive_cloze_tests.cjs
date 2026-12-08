// 原文、词库与理由的绑定，不将填满或语法猜测当成正确性。
const test=require('node:test'),assert=require('node:assert/strict');
const lab=require('../public/interactive-cloze.js');
const config={type:'cloze_lab'},state={schemaVersion:1,contentVersion:1,choices:[null,null],reasons:['',''],focusedGap:0};
const course={type:'cloze_lab',datasetId:'course_cloze',sourceLabel:'上传材料片段（协议示例）',fragments:['  Café 🌱\n',' <b>原文</b> ','。'],options:[{id:'a',text:'first'},{id:'b',text:'then'}]};
const independent={type:'cloze_lab',datasetId:'course_cloze',mode:'multiple_choice',sourceLabel:'自编逐空选项（协议示例）',
  fragments:['A ',' B ',' C'],gapOptions:[[{id:'a',text:'before'},{id:'b',text:'while'}],[{id:'a',text:'Then'},{id:'c',text:'Instead'}]]};
test('46种选择/复用组合保留未填状态，填满和理由均不构成正确性结论',()=>{
  let accepted=0;
  for(const a of [null,'because','and','but','although'])for(const b of [null,'because','and','but','although'])for(const allowReuse of [false,true]){
    const value={...state,choices:[a,b],reasons:['解释一','解释二']};
    if(!allowReuse&&a!==null&&a===b){assert.throws(()=>lab.calculate({...config,allowReuse},value,1));continue;}
    const observed=lab.calculate({...config,allowReuse},value,1),count=[a,b].filter(x=>x!==null).length;
    assert.equal(observed.filledCount,count);assert.equal(observed.allFilled,count===2);assert.equal(observed.correctness,null);assert.equal(observed.scoringEligible,false);
    assert.deepEqual(observed.gaps.map(g=>g.optionId),[a,b]);assert.equal(observed.gaps[1].reason,'解释二');accepted++;
  }
  assert.equal(accepted,46);
});
test('原文空白、重音、表情和标记保持原样；课程材料不冒充自编示例',()=>{
  const observed=lab.calculate(course,{...state,choices:['a','b']},1);
  assert.equal(observed.passageWithChoices,'  Café 🌱\nfirst <b>原文</b> then。');assert.deepEqual(observed.sourceFragments,course.fragments);
  assert.equal(observed.dataKind,'course_provided_text_not_verified');assert.equal(observed.referenceUrl,null);
  const checked=lab.validate(course);checked.fragments[0]='修改副本';checked.options[0].text='修改副本';assert.equal(course.fragments[0],'  Café 🌱\n');assert.equal(course.options[0].text,'first');
  assert.throws(()=>lab.validate({...config,fragments:course.fragments,options:course.options}));
});
test('UTF8字节边界、固定资料、自报成绩及私有答案拒绝',()=>{
  lab.calculate(config,{...state,reasons:['🌱'.repeat(120),'']},1);
  assert.throws(()=>lab.calculate(config,{...state,reasons:['🌱'.repeat(121),'']},1));
  assert.throws(()=>lab.calculate(config,{...state,reasons:[String.fromCharCode(0xd800),'']},1));
  for(const patch of [{fragments:['替换原文']},{options:[]},{score:100},{correctness:true},{choices:['unknown',null]},{choices:[true,null]},{reasons:['只有一项']},{focusedGap:2},{contentVersion:2}])assert.throws(()=>lab.calculate(config,{...state,...patch},1));
  for(const key of ['answer','answers','correctAnswer','correctAnswers','solution','solutions','score','expectedChoices','correctOptionIds','assessmentCriteria'])assert.throws(()=>lab.validate({...course,[key]:null}));
  for(const patch of [{fragments:['','']},{sourceLabel:''},{sourceUrl:'javascript:alert(1)'},{sourceUrl:'https://example.org/\n'},{sourceUrl:'https://example.org/a\\b'},{allowReuse:'true'},{fragments:['a','b','c','d']},{options:[{id:'a',text:'x'},{id:'a',text:'y'}]},{options:[{id:'a',text:'x'},{id:'b',text:'x'}]},{options:[{id:'a',text:'x',correct:true},{id:'b',text:'y'}]}])assert.throws(()=>lab.validate({...course,...patch}));
});

test('逐空候选作用域独立，相同标识可代表不同词语且不占用其它空位',()=>{
  const observed=lab.calculate(independent,{...state,choices:['a','a']},1);
  assert.deepEqual(observed.gaps.map(gap=>gap.selectedText),['before','Then']);
  assert.equal(observed.passageWithChoices,'A before B Then C');assert.equal(observed.correctness,null);
  assert.ok(!Object.hasOwn(observed,'wordBank')&&!Object.hasOwn(observed,'allowReuse'));
  assert.deepEqual(lab.validate(lab.validate(independent)),lab.validate(independent));
  assert.throws(()=>lab.calculate(independent,{...state,choices:['a','b']},1));
  for(const patch of [{mode:'unknown'},{options:[]},{allowReuse:false},{gapOptions:independent.gapOptions.slice(0,1)},
    {gapOptions:[[{id:'a',text:'only'}],independent.gapOptions[1]]},
    {gapOptions:[[{id:'a',text:'one',answer:true},{id:'b',text:'two'}],independent.gapOptions[1]]}])assert.throws(()=>lab.validate({...independent,...patch}));
  assert.throws(()=>lab.validate({...config,gapOptions:independent.gapOptions}));
  const copy=lab.validate(independent);copy.gapOptions[0][0].text='修改副本';assert.equal(independent.gapOptions[0][0].text,'before');
});

test('20个空位、16000字节原文和共享词库扩展边界',()=>{
  const value={...independent,fragments:['p'.repeat(800),...Array(20).fill('q'.repeat(760))],
    gapOptions:Array.from({length:20},(_,i)=>[{id:'a',text:'word'+i},{id:'b',text:'choice'+i}])};
  const large={schemaVersion:1,contentVersion:1,choices:Array(20).fill('a'),reasons:Array(20).fill('r'.repeat(480)),focusedGap:19};
  const observed=lab.calculate(value,large,1);assert.equal(observed.gapCount,20);assert.equal(observed.gaps[19].selectedText,'word19');
  assert.throws(()=>lab.validate({...value,fragments:[...value.fragments,'x']}));
  const tooLong=[...value.fragments];tooLong[1]+='x';assert.throws(()=>lab.validate({...value,fragments:tooLong}));
  const bank={...course,fragments:value.fragments,options:Array.from({length:24},(_,i)=>({id:'w'+i,text:'word'+i}))};
  assert.equal(lab.calculate(bank,{...large,choices:Array.from({length:20},(_,i)=>'w'+i)},1).allFilled,true);
  assert.throws(()=>lab.validate({...bank,options:[...bank.options,{id:'extra',text:'extra'}]}));
});

test('自由填写保留原字、大小写、空格、短语及逐空理由，填满仍不判分',()=>{
  const source={...course,mode:'free_text'};delete source.options;
  const input={...state,choices:[' Has been ',"don't 🌱"],reasons:['原始理由','理由二']},original=JSON.stringify(input);
  const observed=lab.calculate(source,input,1);
  assert.equal(JSON.stringify(input),original);assert.deepEqual(observed.choices,input.choices);
  assert.equal(observed.gaps[0].enteredText,' Has been ');assert.equal(observed.gaps[1].reason,'理由二');
  assert.equal(observed.passageWithChoices,"  Café 🌱\n Has been  <b>原文</b> don't 🌱。");
  assert.equal(observed.allFilled,true);assert.equal(observed.correctness,null);assert.equal(observed.scoringEligible,false);
  assert.ok(!Object.hasOwn(observed,'wordBank')&&!Object.hasOwn(observed,'gapOptions')&&!Object.hasOwn(observed.gaps[0],'optionId'));
  assert.deepEqual(lab.validate(lab.validate(source)),lab.validate(source));
  const spaces=' \u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u202f\u205f\u3000';
  const blank=lab.calculate(source,{...input,choices:[null,spaces]},1);assert.equal(blank.filledCount,0);assert.equal(blank.gaps[1].enteredText,spaces);
  assert.equal(lab.calculate(source,{...input,choices:['',null]},1).filledCount,0);
  assert.equal(lab.calculate(source,{...input,choices:['🌱'.repeat(30),'<img src=x onerror=alert(1)>']},1).filledCount,2);
});

test('自由填写拒绝候选混用、标准答案、超长、多行、伪造版本和结果',()=>{
  const source={...course,mode:'free_text'};delete source.options;
  for(const key of ['options','gapOptions','allowReuse','expectedResponses','correctResponses','acceptedAnswers'])assert.throws(()=>lab.validate({...source,[key]:null}));
  assert.throws(()=>lab.validate({type:'cloze_lab',mode:'free_text'}));
  for(const value of ['🌱'.repeat(31),'a'.repeat(121),'a\nb','a\tb','a\rb','a\u0085b','a\u2028b','a\u2029b',String.fromCharCode(0xd800),true,42])
    assert.throws(()=>lab.calculate(source,{...state,choices:[value,null]},1));
  for(const patch of [{mode:'word_bank'},{contentVersion:2},{correctness:true},{score:100},{fragments:['改写']}])assert.throws(()=>lab.calculate(source,{...state,...patch},1));
  const large={...source,fragments:['p'.repeat(800),...Array(20).fill('q'.repeat(760))]};
  assert.equal(lab.calculate(large,{schemaVersion:1,contentVersion:1,choices:Array(20).fill('🌱'.repeat(30)),reasons:Array(20).fill('r'.repeat(480)),focusedGap:19},1).filledCount,20);
});
