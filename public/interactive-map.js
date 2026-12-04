/* 离线经纬度与球面距离探索；海岸线仅为概略背景，不表示导航路线或行政边界。 */
(function(root,factory){
  const api=factory(typeof module==='object'&&module.exports?require('./geography-coastline-data.js'):root.GangyiCoastline);
  if(typeof module==='object'&&module.exports)module.exports=api;else root.GangyiInteractiveMap=api;
})(typeof globalThis==='object'?globalThis:this,function(coast){
  'use strict';
  const radius=6371, radiusSource='https://nssdc.gsfc.nasa.gov/planetary/factsheet/earthfact.html';
  const own=(value,key,fallback)=>Object.hasOwn(value,key)?value[key]:fallback;
  const bytes=value=>new TextEncoder().encode(value).length;
  function number(value,min,max){
    if(typeof value!=='number'||!Number.isFinite(value)||value<min||value>max)throw new Error('经纬度须为范围内的有限数值。');
    return value;
  }
  function text(value,max,empty=false){
    if(typeof value!=='string'||(!empty&&!value)||bytes(value)>max||/[\x00-\x1f]/.test(value))throw new Error('地点文本为空、过长或含控制字符。');
    return value;
  }
  function id(value){text(value,48);if(!/^[A-Za-z0-9_-]+$/.test(value))throw new Error('地点标识无效。');return value;}
  const defaultPoints=()=>[
    {id:'a',label:'示例点A（自编坐标）',latitude:0,longitude:0,sourceUrl:null,timeLabel:''},
    {id:'b',label:'示例点B（自编坐标）',latitude:0,longitude:90,sourceUrl:null,timeLabel:''}];
  function pointById(points,key){const point=points.find(p=>p.id===key);if(!point)throw new Error('所选地点不属于本课配置。');return point;}
  function validate(source){
    if(!source||typeof source!=='object'||Array.isArray(source)||source.type!=='map_lab'||own(source,'schemaVersion',1)!==1)throw new Error('地图组件类型或版本无效。');
    const datasetId=own(source,'datasetId','illustrative_coordinates');let points=defaultPoints();
    if(datasetId==='course_locations'){
      if(!Array.isArray(source.points)||source.points.length<2||source.points.length>12)throw new Error('课程地点须为2至12项。');
      const ids=new Set();
      points=source.points.map(point=>{
        if(!point||typeof point!=='object'||Array.isArray(point)||Object.keys(point).some(k=>!['id','label','latitude','longitude','sourceUrl','timeLabel'].includes(k)))throw new Error('地点含未支持的数据字段。');
        const key=id(point.id);if(ids.has(key))throw new Error('地点标识不能重复。');ids.add(key);
        const url=text(point.sourceUrl,2048);if(url.length<9||!url.startsWith('https://')||url.includes(' '))throw new Error('地点来源须为HTTPS链接。');
        return {id:key,label:text(point.label,120),latitude:number(point.latitude,-90,90),longitude:number(point.longitude,-180,180),sourceUrl:url,timeLabel:text(own(point,'timeLabel',''),120,true)};
      });
    }else if(datasetId!=='illustrative_coordinates'||Object.hasOwn(source,'points')&&
      (!Array.isArray(source.points)||source.points.length!==2||source.points.some((p,i)=>!p||Object.keys(p).length!==6||Object.keys(points[i]).some(k=>p[k]!==points[i][k]))))throw new Error('未知地点集或试图把课程地点冒充自编示例。');
    const selectedId=id(own(source,'selectedId',points[0].id)),comparisonId=id(own(source,'comparisonId',points[1].id));
    pointById(points,selectedId);pointById(points,comparisonId);
    return {type:'map_lab',schemaVersion:1,datasetId,points,selectedId,comparisonId,
      probeLatitude:number(own(source,'probeLatitude',0),-90,90),probeLongitude:number(own(source,'probeLongitude',0),-180,180)};
  }
  function checkedState(source,state,version){
    const config=validate(source);
    if(!Number.isSafeInteger(version)||version<1||!state||Array.isArray(state)||Object.keys(state).length!==6||state.schemaVersion!==1||state.contentVersion!==version||
      !['selectedId','comparisonId','probeLatitude','probeLongitude'].every(k=>Object.hasOwn(state,k)))throw new Error('地图状态已过期或含固定资料、结果、分数。');
    const selectedId=id(state.selectedId),comparisonId=id(state.comparisonId);pointById(config.points,selectedId);pointById(config.points,comparisonId);
    return {schemaVersion:1,contentVersion:version,selectedId,comparisonId,probeLatitude:number(state.probeLatitude,-90,90),probeLongitude:number(state.probeLongitude,-180,180)};
  }
  function centralAngle(latA,lonA,latB,lonB){
    const rad=Math.PI/180,a=latA*rad,b=lonA*rad,c=latB*rad,d=lonB*rad;
    const ux=Math.cos(a)*Math.cos(b),uy=Math.cos(a)*Math.sin(b),uz=Math.sin(a),vx=Math.cos(c)*Math.cos(d),vy=Math.cos(c)*Math.sin(d),vz=Math.sin(c);
    return Math.atan2(Math.hypot(uy*vz-uz*vy,uz*vx-ux*vz,ux*vy-uy*vx),ux*vx+uy*vy+uz*vz);
  }
  function calculate(source,input,version){
    const config=validate(source),state=checkedState(config,input,version),a=pointById(config.points,state.selectedId),b=pointById(config.points,state.comparisonId);
    const angle=centralAngle(a.latitude,a.longitude,b.latitude,b.longitude);
    return {...state,datasetId:config.datasetId,selectedPoint:a,comparisonPoint:b,latitudeDifferenceDeg:b.latitude-a.latitude,
      longitudeSeparationDeg:Math.abs((b.longitude-a.longitude+540)%360-180),comparisonCentralAngleDeg:angle*180/Math.PI,
      comparisonDistanceKm:angle*radius,probeToSelectedKm:centralAngle(state.probeLatitude,state.probeLongitude,a.latitude,a.longitude)*radius,
      containsPole:Math.abs(a.latitude)===90||Math.abs(b.latitude)===90,sphereRadiusKm:radius,distanceUnit:'km',radiusSourceUrl:radiusSource,
      dataKind:config.datasetId==='course_locations'?'course_provided_not_verified':'illustrative_not_observed',distanceModel:'spherical_short_great_circle_arc',
      projection:'equirectangular_illustration',kind:'exploration',scoringEligible:false,inputSource:'browser_report',resultSource:'program_calculation'};
  }
  // 跨反经线的海岸段分断，避免把边缘两端连成横穿整图的长线。
  function coastlinePath(lines){
    return lines.map(line=>{let previous=null;return line.map(([lon,lat])=>{
      const command=previous===null||Math.abs(lon-previous)>180?'M':'L';previous=lon;return command+((lon+180)*2)+','+((90-lat)*2);
    }).join('');}).join('');
  }
  function mount(host,source,options={}){
    const config=validate(source),version=options.contentVersion;
    if(!coast||coast.datasetId!=='natural-earth-5.1.2-coastline-110m'||!Array.isArray(coast.lines))throw new Error('固定地图背景未加载，请重试本项素材。');
    const initial=()=>({schemaVersion:1,contentVersion:version,selectedId:config.selectedId,comparisonId:config.comparisonId,probeLatitude:config.probeLatitude,probeLongitude:config.probeLongitude});
    let state=checkedState(config,initial(),version),restored=false,invalid=false;
    if(options.state)try{state=checkedState(config,options.state,version);restored=true;}catch(_){invalid=true;}
    const doc=host.ownerDocument,controller=new AbortController(),bindings=[];
    const node=(tag,value='',className='')=>{const element=doc.createElement(tag);element.textContent=value;element.className=className;return element;};
    const svg=(tag,attrs)=>{const element=doc.createElementNS('http://www.w3.org/2000/svg',tag);for(const [key,value]of Object.entries(attrs))element.setAttribute(key,String(value));return element;};
    const listen=(target,event,handler)=>target.addEventListener(event,handler,{signal:controller.signal});
    const display=value=>Number(value).toLocaleString('zh-CN',{maximumSignificantDigits:8});
    const frame=node('section','','il-lab il-subject');frame.dataset.labType='map_lab';
    frame.append(node('p','选择两个地点，比较纬度差、短经度角与球面最短弧距离；再移动探针，观察它到地点A的距离。','il-instruction'));
    frame.append(node('p',config.datasetId==='course_locations'?'地点与时期来自本课提供的资料，链接和内容尚未自动核验。':'默认地点是自编坐标，用于理解经纬度，不代表真实观测地点。','il-note'));
    const controls=node('div','','il-lab-controls'),note=node('p','','il-note');note.setAttribute('role','status');
    const changed=kind=>{update();options.onChange?.(checkedState(config,state,version),{kind:kind||'change'});};
    function select(label,key){
      const row=node('label',label,'il-lab-control'),field=node('select');field.setAttribute('aria-label',label);
      for(const point of config.points){const option=node('option',point.label);option.value=point.id;field.append(option);}
      listen(field,'change',()=>{state[key]=field.value;changed();});bindings.push(()=>{field.value=state[key];});row.append(field);controls.append(row);
    }
    function input(label,key,min,max){
      const row=node('label',label,'il-lab-control'),field=node('input');field.type='number';field.min=String(min);field.max=String(max);field.step='any';field.setAttribute('aria-label',label);
      listen(field,'input',()=>{if(!field.value.trim()||field.validity.badInput){note.textContent='请填写范围内的经纬度，已保存的有效探索保留。';return;}
        try{state[key]=number(Number(field.value),min,max);note.textContent='';changed();}catch(error){note.textContent=error.message;}});
      listen(field,'keydown',event=>{if(!['ArrowUp','ArrowDown'].includes(event.key)||event.ctrlKey||event.metaKey||event.altKey)return;event.preventDefault();
        field.value=String(Math.max(min,Math.min(max,state[key]+(event.key==='ArrowUp'?1:-1))));field.dispatchEvent(new doc.defaultView.Event('input',{bubbles:true}));});
      bindings.push(force=>{if(force||doc.activeElement!==field)field.value=String(state[key]);});row.append(field);controls.append(row);
    }
    select('地点A','selectedId');select('地点B','comparisonId');input('探针纬度（−90至90°）','probeLatitude',-90,90);input('探针经度（−180至180°）','probeLongitude',-180,180);
    const map=svg('svg',{viewBox:'0 0 720 360',width:'100%',role:'img','aria-label':'概略海岸线与经纬网；左西经180度、右东经180度，上北纬90度、下南纬90度。'});
    map.style.cssText='display:block;background:var(--dc-bg,#f5f8fc);overflow:visible;margin:16px 0 8px';
    const grid=svg('g',{stroke:'var(--dc-line,#dfe6ef)','stroke-width':1,fill:'none'});
    for(let lon=-180;lon<=180;lon+=30)grid.append(svg('line',{x1:(lon+180)*2,x2:(lon+180)*2,y1:0,y2:360}));
    for(let lat=-90;lat<=90;lat+=30)grid.append(svg('line',{x1:0,x2:720,y1:(90-lat)*2,y2:(90-lat)*2}));
    map.append(grid,svg('path',{d:coastlinePath(coast.lines),stroke:'var(--dc-muted,#5e6d82)','stroke-width':1,fill:'none','vector-effect':'non-scaling-stroke'}));
    const markers=svg('g',{});map.append(markers);
    const locations=node('div'),result=node('p','','il-lab-result');result.setAttribute('aria-live','polite');
    frame.append(controls,map,node('p','左：180°W · 中：0° · 右：180°E；上：90°N · 下：90°S。圆形为A、方形为B、叉形为探针，重合时见下方坐标。','il-note'),locations,result);
    const comparison=node('p','','il-note');frame.append(comparison);
    frame.append(node('p','此图为等距圆柱投影示意，不能按图上线长量球面距离。两侧180°经线是同一条经线；球极经度不唯一，投影上同一极点可位于整条上边或下边。','il-note'),
      node('p','球面距离按半径6371 km计算，是理想球面最短弧的近似；不是真实椭球精密测距、交通路线或耗时。海岸线为Natural Earth 5.1.2的1:110m概略数据，不含国界、地形、人口或资源，也不从距离推断历史因果。探索不计成绩。','il-note'));
    function link(label,url){const value=node('a',label);value.href=url;value.target='_blank';value.rel='noopener noreferrer';return value;}
    const sources=node('p','','il-note');sources.append(link('海岸线来源',coast.sourceUrl),doc.createTextNode(' · '),link('公开领域条款',coast.termsUrl),doc.createTextNode(' · '),link('球体半径依据：NASA',radiusSource));frame.append(sources,note);
    note.textContent=invalid?'旧草稿与本课配置不符，已重新开始。':restored?'已恢复上次探索。':'';
    const actions=node('div','','il-lab-actions'),reset=node('button','重置探索','dc-button');reset.type='button';
    listen(reset,'click',()=>{state=initial();bindings.forEach(bind=>bind(true));note.textContent='已恢复本课初始比较。';changed('reset');});actions.append(reset);
    if(options.onExplain){const explain=node('button','请老师解释当前结果','dc-button');explain.type='button';listen(explain,'click',async()=>{explain.disabled=true;try{await options.onExplain(checkedState(config,state,version));}catch(_){note.textContent='解释请求未完成，可以稍后重试。';}finally{explain.disabled=false;}});actions.append(explain);}
    frame.append(actions);host.append(frame);
    function update(){
      bindings.forEach(bind=>bind(false));const observed=calculate(config,state,version);markers.replaceChildren();locations.replaceChildren();
      function marker(lat,lon,shape){
        const x=(lon+180)*2,y=(90-lat)*2,attrs={stroke:'var(--dc-accent,#3d61ce)','stroke-width':2.5,'vector-effect':'non-scaling-stroke',fill:'var(--dc-bg,#f5f8fc)'};
        markers.append(shape==='circle'?svg('circle',{cx:x,cy:y,r:7,...attrs}):shape==='square'?svg('rect',{x:x-5,y:y-5,width:10,height:10,...attrs}):svg('path',{d:`M${x-6},${y-6}L${x+6},${y+6}M${x-6},${y+6}L${x+6},${y-6}`,...attrs}));
      }
      for(const [label,point,shape]of [['A',observed.selectedPoint,'circle'],['B',observed.comparisonPoint,'square']]){
        marker(point.latitude,point.longitude,shape);const row=node('p',`${label}：${point.label} · 纬度${display(point.latitude)}°，经度${display(point.longitude)}°${point.timeLabel?' · 资料时期：'+point.timeLabel:''}`,'il-note');
        if(point.sourceUrl)row.append(doc.createTextNode(' · '),link('查看地点来源',point.sourceUrl));locations.append(row);
      }
      marker(state.probeLatitude,state.probeLongitude,'cross');locations.append(node('p',`探针：纬度${display(state.probeLatitude)}°，经度${display(state.probeLongitude)}°。`,'il-note'));
      result.textContent=`A与B的球面最短弧约 ${display(observed.comparisonDistanceKm)} km；探针到A约 ${display(observed.probeToSelectedKm)} km。`;
      comparison.textContent=`B减A纬度差 ${display(observed.latitudeDifferenceDeg)}°；短经度角 ${display(observed.longitudeSeparationDeg)}°；球心角 ${display(observed.comparisonCentralAngleDeg)}°。经度角差不能直接当作球面距离。`;
    }
    update();return {getState:()=>checkedState(config,state,version),destroy(){controller.abort();frame.remove();}};
  }
  return Object.freeze({validate,checkedState,calculate,coastlinePath,mount});
});
