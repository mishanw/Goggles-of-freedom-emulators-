// Telemetry charts: ChatGPT's Black Hole Analyzer 0.2, kept as it was except for the hooks to the rest of the page.
const Tele=(()=>{
let onNew=()=>{},onShow=()=>{},onMove=()=>{}
const $=id=>document.getElementById('t-'+id)
const colors=['#60e3c1','#75adff','#ed98ee','#f9ce74','#99d8ff','#c7ed8a']
const header='t_ms,kind,name,value,unit,status,source,age_ms'
const statuses=['ok','stale','read_error','unsupported','freshness_unknown']
function el(tag,text,root){let n=document.createElement(tag);n.textContent=text;root.append(n);return n}
function fields(s){
 if(!s.includes('"'))return s.split(',')
 let a=[],v='',q=false,end=false
 for(let i=0;i<s.length;i++){
  let c=s[i]
  if(q){if(c!='"')v+=c;else if(s[i+1]=='"'){v+='"';i++}else{q=false;end=true}}
  else if(c==','){a.push(v);v='';end=false}
  else if(c=='"'&&!v&&!end)q=true
  else if(end||c=='"')throw Error('Invalid CSV quoting')
  else v+=c
 }
 if(q)throw Error('Unclosed quote')
 return [...a,v]
}
function parse(text,name){
 let partial=!text.endsWith('\n'), lines=text.slice(0,text.lastIndexOf('\n')+1).replace(/^\uFEFF/,'').split(/\r?\n/)
 if(lines.shift()!==header)throw Error(name+' — expected a tgbb-0.2 CSV header')
 let meta=Object.create(null),rows=[],last=-1,first
 for(let [idx,line] of lines.entries()){
  if(!line)continue
  let fail=msg=>{throw Error(name+' · line '+(idx+2)+' · '+msg)}
  let f=fields(line),[time,k,n,v,u,s,src,age]=f,t=Number(time)
  if(f.length!==8||!n||!['metric','meta','event'].includes(k)||!statuses.includes(s))fail('Invalid row or status')
  if(!/^\d+$/.test(time)||!Number.isSafeInteger(t)||t<last||age&&!/^\d+$/.test(age))fail('Invalid time or age')
  last=t;first??=t
  if(k==='meta'){if(n in meta&&meta[n]!==v)fail('Conflicting '+n);meta[n]=v;continue}
  if(k==='metric'&&(['unsupported','read_error'].includes(s)!==(v==='')))fail('Value does not match status')
  let x=v.trim()!==''&&Number.isFinite(+v)?+v:null
  rows.push({t,k,n,v,u,s,src,age,x})
 }
 for(let key of ['schema','session','model','firmware','recorder'])if(!meta[key])throw Error(name+' — missing '+key)
 if(meta.schema!=='tgbb-0.2')throw Error('Unsupported schema '+meta.schema)
 return {name,meta,rows,first,last,partial}
}
function analyze(parts){
 parts.sort((a,b)=>a.first-b.first||a.name.localeCompare(b.name,undefined,{numeric:true}))
 let {meta,first}=parts[0],last=parts.at(-1).last,events=[],channels=new Map(),notes=[],breaks=[],switches=[],ok=0,errors=0,flagged=0
 for(let [i,p] of parts.entries()){
  if(p.partial)notes.push(p.name+' — unfinished last line ignored')
  if(i){
   let prev=parts[i-1]
   for(let key of ['session','model','firmware','recorder','boot','time_base'])if(meta[key]!==p.meta[key])throw Error('Cannot combine different '+key+' values. Open separately.')
   if(p.first<prev.last||prev.partial||!prev.rows.some(r=>r.n==='stop'&&r.v==='size_limit'&&r.k==='event')||!p.rows.some(r=>r.n==='start'&&r.v==='continued'&&r.k==='event'))throw Error('Expected non-overlapping size_limit / continued parts of one session.')
   let num=a=>Number(a.name.match(/rec_(\d+)\.csv$/i)?.[1])
   if(num(p)-num(prev)>1){notes.push('Missing recording part before '+p.name);breaks.push(p.first)}
  }
  for(let r of p.rows){
   if(r.k==='event'){events.push(r);if(r.n==='gap')breaks.push(r.t);if(r.n==='rx_selection')switches.push(r.t);continue}
   let key=JSON.stringify([r.n,r.u,r.src])
   if(!channels.has(key))channels.set(key,{n:r.n,u:r.u,src:r.src,rows:[],count:0,sum:0,min:Infinity,max:-Infinity,counts:Object.fromEntries(statuses.map(s=>[s,0]))})
   let c=channels.get(key);c.rows.push(r);c.counts[r.s]++
   if(r.s==='ok'){ok++;c.lastGood=r.t;if(r.x!==null){c.count++;c.sum+=r.x;c.min=Math.min(c.min,r.x);c.max=Math.max(c.max,r.x)}}
   else if(r.s==='read_error')errors++;else flagged++
  }
 }
 let stop=parts.at(-1).rows.filter(r=>r.k==='event').at(-1)
 let early=[...channels.values()].filter(c=>c.lastGood!==undefined&&last-c.lastGood>60000)
 if(early.length)notes.push(early.length+' of '+channels.size+' channels have no OK reading in the final minute. See Last OK in channel statistics.')
 let state=stop?.n!=='stop'?'Recording or cut off':stop.v==='size_limit'?'Continues in next file':stop.v==='end_of_log'?'End of log':'Stopped'
 if(parts[0].rows.some(r=>r.k==='event'&&r.n==='start'&&r.v==='continued'))notes.push('Starts mid-session')
 return {meta,first,last,events,channels:[...channels.values()],notes,breaks,switches,ok,errors,flagged,state,names:parts.map(p=>p.name)}
}
let data,lo,hi,at,graphs=[],generation=0,watching=false,drag=null
const num=x=>Number.isFinite(x)?x.toLocaleString('en-US',{maximumFractionDigits:3}):'—'
const fmt=t=>[Math.floor(t/3600000),Math.floor(t/60000)%60,Math.floor(t/1000)%60].map(v=>String(v).padStart(2,'0')).join(':')
const elapsed=t=>fmt(t-data.first)+'.'+String(Math.round(t-data.first)%1000).padStart(3,'0')
const label=c=>c.n.replace(/^dji_/,'DJI ').replaceAll('_',' ')
const unit=u=>u==='degC'?'°C':u
function stats(){
 return [['Channel','Source','Unit','Min','Mean','Max','Last OK (elapsed)','OK','Errors','Stale','Unverified','Unsupported'],...data.channels.map(c=>[c.n,c.src,c.u,...[c.min,c.sum/c.count,c.max].map(x=>Number.isFinite(x)?+x.toFixed(4):'—'),c.lastGood===undefined?'—':elapsed(c.lastGood),...['ok','read_error','stale','freshness_unknown','unsupported'].map(s=>c.counts[s])])]
}
function present(d,keep=false){
 if(!keep)onNew()
 if(d.names.some(n=>n.toLowerCase()==='latest.csv'))d.notes.push('Newest values only · no recording history in latest.csv.')
 let follow=!keep||hi>=data.last,stick=!keep||at>=data.last,range=keep?hi-lo:0,full=!keep||lo===data.first&&follow
 data=d
 if(full||lo<d.first||hi>d.last){lo=d.first;hi=d.last}
 else if(follow){hi=d.last;lo=Math.max(d.first,hi-range)}
 if(stick||at<lo||at>hi)at=hi
 $('report').hidden=false;onShow()
 $('title').textContent=d.names.join('  +  ')
 $('state').textContent=(watching?'Watching · ':'')+d.state
 $('subtitle').textContent=[d.meta.model,'Firmware '+d.meta.firmware,d.meta.recorder,d.meta.time_base==='first_line'?'Relative to first log line':'Device clock · '+(d.meta.time_base||'boot')].join('   /   ')
 $('notice').textContent=d.notes.join('\n')
 $('summary').replaceChildren()
 for(let [k,v] of [['Elapsed',fmt(d.last-d.first)],['OK readings',num(d.ok)],['Read errors',num(d.errors)],['Other flagged',num(d.flagged)]]){
  let a=el('article','',$('summary'));el('small',k,a);let b=el('strong',v,a);if(k==='Read errors'&&d.errors)b.className='amber'
 }
 $('meta').textContent=Object.entries(d.meta).map(([k,v])=>k+'   '+v).join('\n')
 $('table').replaceChildren();let table=el('table','',$('table'))
 let filter=$('filter'),prior=keep?filter.value:''
 filter.replaceChildren(new Option('All channels',''))
 stats().forEach((row,i)=>{
  let tr=el('tr','',table)
  row.forEach((v,j)=>{let cell=el(i?'td':'th',v,tr);if(i&&j>=8&&v)cell.className='amber'})
  if(i)filter.add(new Option(row[0]+' · '+row[1]+' '+row[2],String(i)))
 })
 filter.value=prior
 $('eventTitle').textContent='Events · '+d.events.length
 $('eventList').replaceChildren()
 for(let e of d.events){
  let b=el('button',elapsed(e.t)+'  '+e.n+' '+e.v,$('eventList'))
  b.onclick=()=>{lo=d.first;hi=d.last;at=e.t;paint();$('bar').scrollIntoView()}
 }
 build()
}
function build(){
 graphs=[];$('plots').replaceChildren()
 let groups=new Map()
 data.channels.forEach((c,i)=>{
  if($('filter').value&&+$('filter').value!==i+1)return
  let key=c.u||c.n
  if(!groups.has(key))groups.set(key,[])
  groups.get(key).push(c)
 })
 const order=['degC','rpm','%','MiB','mV','raw','bool']
 for(let [u,all] of [...groups].sort(([a],[b])=>(order.indexOf(a)+1||99)-(order.indexOf(b)+1||99))){
  for(let i=0;i<all.length;i+=6){
   let series=all.slice(i,i+6)
   let card=el('div','',$('plots'));card.className='card'
   let title=el('h2',({degC:'Temperature',rpm:'Fan speed',MiB:'Memory',mV:'Voltage','%':'Percentage',bool:'State'})[u]||(series.every(c=>/^rx_/.test(c.n))?'Antenna strength':label(series[0])),card)
   el('small','  /  '+unit(u),title)
   let canvas=el('canvas','',card),legend=el('div','',card);legend.className='legend'
   let tags=series.map((c,j)=>{let tag=el('span','',legend);tag.style.setProperty('--ink',colors[j]);return tag})
   let g={canvas,series,tags};graphs.push(g)
   let locate=e=>Math.round(lo+Math.max(0,Math.min(1,(e.clientX-canvas.getBoundingClientRect().left-55)/Math.max(1,canvas.clientWidth-71)))*(hi-lo))
   canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);drag=locate(e);inspect(drag)}
   canvas.onpointermove=e=>inspect(locate(e))
   canvas.onpointercancel=()=>{drag=null;inspect(at)}
   canvas.onpointerup=e=>{let t=locate(e);if(drag!==null&&Math.abs(t-drag)>Math.max(1,(hi-lo)*.015)){lo=Math.min(t,drag);hi=Math.max(t,drag)}drag=null;at=t;paint()}
   canvas.ondblclick=reset
  }
 }
 paint()
}
function index(rows,t){
 let l=0,h=rows.length
 while(l<h){let m=(l+h)>>1;if(rows[m].t<=t)l=m+1;else h=m}
 return l-1
}
function draw(g){
 let {canvas,series}=g,w=canvas.clientWidth,h=190,dpr=window.devicePixelRatio||1
 canvas.width=w*dpr;canvas.height=h*dpr
 let ctx=canvas.getContext('2d');ctx.scale(dpr,dpr)
 let low=Infinity,high=-Infinity
 let slices=series.map(c=>c.rows.slice(index(c.rows,lo-1)+1,index(c.rows,hi)+1))
 for(let rows of slices)for(let r of rows)if(r.x!==null){low=Math.min(low,r.x);high=Math.max(high,r.x)}
 let empty=low===Infinity
 if(empty||series[0].u==='bool'){low=0;high=1}else if(low===high){low--;high++}
 const X=t=>55+(w-71)*(t-lo)/Math.max(1,hi-lo),Y=v=>153-(v-low)*132/(high-low)
 g.X=X
 ctx.font='11px Consolas,monospace';ctx.fillStyle='#99acc1';ctx.strokeStyle='#263647'
 for(let i=0;i<=4;i++){
  let y=21+33*i;ctx.textAlign='right'
  if(!empty)ctx.fillText(num(high-i*(high-low)/4),49,y+4,47)
  ctx.beginPath();ctx.moveTo(55,y);ctx.lineTo(w-16,y);ctx.stroke()
 }
 let steps=Math.max(1,Math.floor((w-71)/110))
 for(let i=0;i<=steps;i++){
  let t=Math.round(lo+(hi-lo)*i/steps);ctx.textAlign=i===0?'left':i===steps?'right':'center'
  ctx.fillText(hi-lo<10000?elapsed(t):fmt(t-data.first),X(t),184)
 }
 if(empty){ctx.textAlign='center';ctx.fillText('No numeric samples in range',w/2,90)}
 for(let e of data.events)if(e.t>=lo&&e.t<=hi){ctx.fillStyle=e.n==='gap'?'#ff9a62':'#8293aa88';ctx.fillRect(X(e.t),10,1,148)}
 slices.forEach((rows,j)=>{
  let prev=null;ctx.strokeStyle=colors[j];ctx.lineWidth=1.6;ctx.beginPath()
  for(let r of rows){
   let x=X(r.t)
   if(r.s==='read_error'){ctx.fillStyle='#ff7e79';ctx.fillRect(x-1,157,2,7)}
   if(r.x===null){prev=null;continue}
   let y=Y(r.x)
   if(r.s!=='ok'){ctx.fillStyle='#ffbc78';ctx.fillRect(x-2,y-2,4,4);prev=null;continue}
   if(prev&&indexTimes(data.breaks,r.t)===indexTimes(data.breaks,prev.t)&&!(/^rx_/.test(r.n)&&indexTimes(data.switches,r.t)!==indexTimes(data.switches,prev.t))){ // an antenna that was switched off has a hole, not a line
    if(r.u==='bool')ctx.lineTo(x,Y(prev.x))
    ctx.lineTo(x,y)
   }else ctx.moveTo(x,y)
   ctx.fillStyle=colors[j];ctx.fillRect(x-1,y-1,2,2);prev=r
  }
  ctx.stroke()
 })
 g.base=document.createElement('canvas');g.base.width=canvas.width;g.base.height=canvas.height;if(canvas.width)g.base.getContext('2d').drawImage(canvas,0,0)
}
function indexTimes(arr,t){let i=0,h=arr.length;while(i<h){let m=(i+h)>>1;if(arr[m]<=t)i=m+1;else h=m}return i}
function inspect(t,fromPanel=false){
 if(!fromPanel)onMove((t-data.first)/1000)
 at=t;$('scrub').value=t;$('cursor').textContent=elapsed(t)+'  ·  t_ms '+t
 for(let g of graphs){
  let ctx=g.canvas.getContext('2d');ctx.clearRect(0,0,g.canvas.clientWidth,190);if(g.base.width)ctx.drawImage(g.base,0,0,g.canvas.clientWidth,190)
  ctx.fillStyle='#e7f5ffbb';ctx.fillRect(g.X(t)-.5,9,1,155)
  if(drag!==null){ctx.fillStyle='#68dbce33';ctx.fillRect(g.X(drag),9,g.X(t)-g.X(drag),155)}
  g.series.forEach((c,i)=>{
   let r=c.rows[index(c.rows,t)],tag=g.tags[i]
   tag.textContent=label(c)+(g.series.some(other=>other!==c&&other.n===c.n)?' ['+c.src+']':'')+'  '+(!r?'—':(r.v||'—')+' '+(r.s==='ok'?'':r.s+' ')+'@ '+elapsed(r.t)+(t-r.t>10000?' · '+fmt(t-r.t)+' ago':'')+(r.age?' · age '+r.age+' ms':''))
  })
 }
}
function paint(quiet){$('scrub').min=lo;$('scrub').max=hi;graphs.forEach(draw);inspect(at,quiet===true)}
function reset(){lo=data.first;hi=data.last;paint()}
$('scrub').oninput=e=>inspect(+e.target.value)
$('reset').onclick=reset;$('filter').onchange=build
$('zoom').onclick=()=>{let span=Math.max(1,Math.floor((hi-lo)/2));lo=Math.max(data.first,Math.min(at-Math.floor(span/2),data.last-span));hi=Math.min(data.last,lo+span);paint()}
window.addEventListener('resize',()=>{if(data)paint(true)})
$('save').onclick=()=>{
 let csv=stats().map(row=>row.map(v=>'"'+String(v).replace(/^(?=\s*[=+@-])/,(m)=>typeof v==='number'?'':"'").replaceAll('"','""')+'"').join(',')).join('\r\n')
 let a=document.createElement('a');a.download='channel-statistics.csv';a.href=URL.createObjectURL(new Blob([csv+'\r\n'],{type:'text/csv'}));a.click();setTimeout(()=>URL.revokeObjectURL(a.href),2000)
}
function stopWatch(){
 generation++;watching=false;$('pause').hidden=true
 if(data)$('state').textContent=data.state
}
function problem(err){$('notice').textContent=err.message+(data?'\nShowing the last successfully loaded data.':'')}
async function loadFiles(files){
 if(!files.length)return
 stopWatch();let id=generation
 try{
  let parts=[]
  for(let f of files)parts.push(parse(await f.text(),f.name))
  if(id===generation)present(analyze(parts))
 }catch(err){if(id===generation)problem(err)}
}
$('pause').onclick=stopWatch
$('watch').onclick=async()=>{
 if(!window.showOpenFilePicker){$('notice').textContent='Watch file needs a desktop browser with file access, such as Edge or Chrome. Open files works for snapshots.';return}
 try{
  let [handle]=await window.showOpenFilePicker({types:[{description:'Recording',accept:{'text/csv':['.csv']}}]})
  stopWatch();let id=generation,old='',loaded=false
  watching=true;$('pause').hidden=false
  async function poll(){
   if(id!==generation)return
   try{
    let f=await handle.getFile(),key=f.size+'-'+f.lastModified
    if(key!==old){
     let text=await f.text();if(id!==generation)return
     let d=analyze([parse(text,f.name)])
     present(d,loaded&&data.meta.session===d.meta.session&&data.first===d.first)
     old=key;loaded=true
     if(d.state==='Continues in next file'){$('notice').textContent='File rotated. Watch the next recording or open completed parts together.';stopWatch();return}
    }
   }catch(err){if(id===generation){old='';problem(err);$('state').textContent='Waiting for complete data'}}
   if(id===generation)setTimeout(poll,2000)
  }
  poll()
 }catch(err){if(err.name!=='AbortError')problem(err)}
}
function demo(){
 stopWatch()
 let rows=[header]
 for(let [n,v] of Object.entries({schema:'tgbb-0.2',session:'synthetic',model:'Demo',firmware:'simulated',recorder:'example'}))rows.push([0,'meta',n,v,'','ok','demo',''].join(','))
 for(let i=0;i<=240;i++){
  let t=i*1000
  if(i%80===0)rows.push([t,'event',['start','mod_start','mod_stop','stop'][i/80],i===80||i===160?'demo_mod':'','','ok','demo',''].join(','))
  let load=Math.max(0,Math.min(1,(i-80)/60,(220-i)/60))
  for(let [n,x,u] of [['dji_rf_group_temp',36+15*load+Math.sin(i/12),'degC'],['battery_temp',27+i/40,'degC'],['fan_speed',Math.round(3100+3400*load+100*Math.cos(i/6)),'rpm']]){
   let err=n==='dji_rf_group_temp'&&i>=120&&i<126
   rows.push([t,'metric',n,err?'':+x.toFixed(2),u,err?'read_error':'ok','demo',''].join(','))
  }
 }
 present(analyze([parse(rows.join('\n')+'\n','Demo · synthetic readings')]))
}
return {load:loadFiles,demo,stop:stopWatch,paint:()=>data&&paint(true),get has(){return !!data},get test(){return {parse,analyze,fields,get data(){return data},get graphs(){return graphs},get lo(){return lo},get hi(){return hi},get at(){return at},inspect,watching:()=>watching}},
 hooks:h=>({onNew,onShow,onMove}=h),
 show(t){const s=data.first+Math.round(t*1000);if(s<lo||s>hi)return false;inspect(s,true);return true}}
})()
