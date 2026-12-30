// Radio signals: Black Hole Spectrum 0.2 (Claude), with antenna tabs and a marker added from ChatGPT's slice view
const Radio=(()=>{
const $=id=>document.getElementById(id),COL=['#338ced','#e76624','#00a888','#d28e05','#e24d8b','#9887ef']
let S=null,E=null,M=null,V=[0,1],spec=null,name='',files=[],gen=0,wf=null,hover=null,seen=[],watching=false,mrange=null
const note=t=>$('notice').textContent=t||'',busy=t=>$('busy').textContent=t||'',tick=()=>new Promise(r=>setTimeout(r))
const mhz=f=>(f/1e6).toFixed(Math.abs(f)<1e8?3:2),esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))
const tm=s=>s==null||!isFinite(s)?'–':s>=1?s.toFixed(3)+' s':s>=1e-3?(s*1e3).toFixed(3)+' ms':(s*1e6).toFixed(1)+' µs'
const dbs=v=>DB(v).toFixed(1)
for(const k in TYPES)$('type').add(new Option(k+' ('+TYPES[k][1]+')',k))
// ---------- antennas. A: every antenna known; now: in the newest recording. The goggles have six for four receivers, so never six at one moment
const SIX={mid_1:'Middle 1',mid_2:'Middle 2',left_fold:'Left fold-out',left_head:'Left headband',right_fold:'Right fold-out',right_head:'Right headband'},ORDER=[['Middle 1','mid_1'],['Middle 2','mid_2'],['Left (fold-out or headband, not stated)','left'],['Right (fold-out or headband, not stated)','right']]
let A=[],cur=0,sigs=[],pick=null
const goggles=()=>A.some(a=>a.id in SIX),A0=()=>A[cur],many=()=>A.length>1
const ago=t=>{const s=Math.max(0,(Date.now()-t)/1e3);return s<90?Math.round(s)+' s ago':s<5400?Math.round(s/60)+' min ago':'long ago'},fresh=a=>a.now&&(!watching||(!a.late&&Date.now()-a.shown<5000)) // late: the file was old already when it was found
function name4(src,names){const L=src.ants||[src],given=names&&names.length===L.length?names:null
 return L.map((s,i)=>{if(given)return {src:s,id:given[i],label:SIX[given[i]]||given[i]};if(/^iqp/.test(s.type)&&L.length===4)return {src:s,id:ORDER[i][1],label:ORDER[i][0]};return {src:s,id:'a'+(i+1),label:src.ab?'Antenna '+'AB'[i]:'Antenna '+(i+1)}})}
function sigName(s){const g=s.g,c=s.fc+g.band.centre;return (s.fc?mhz(c):(c>=0?'+':'')+mhz(c))+' MHz, '+g.mod.name+(g.steady?', continuous':g.pw?', '+tm(g.pw)+' pulses':'')}
const chosen=()=>sigs.find(s=>pick&&Math.abs(s.fc+s.g.band.centre-pick.c)<Math.max(1e6,.25*s.g.band.width)&&(!pick.pw||!s.g.pw||Math.abs(s.g.pw-pick.pw)<.2*pick.pw))||sigs[0]
// what one antenna got of the chosen signal; an antenna heard earlier answers from its own last recording
function got(a,s){if(!s)return null;const q=a.now?s:(a.sigs||[]).find(o=>Math.abs(o.fc+o.g.band.centre-s.fc-s.g.band.centre)<Math.max(1e6,.25*s.g.band.width)&&!o.g.steady===!s.g.steady&&(s.g.pw==null||o.g.pw==null||Math.abs(o.g.pw-s.g.pw)<.2*s.g.pw));if(!q)return null;const k=a.k,v=q.at[k];return v?{...v,g:q.own[k],best:q.best===k,top:q.best>=0?q.at[q.best].level:null}:null}
function antennas(){ // tabs and the side-by-side table
 $('antbox').hidden=!many();if(!many())return
 const s=chosen(),live=A.filter(fresh),T=$('ants'),keep=T.contains(document.activeElement)&&document.activeElement.dataset.id;T.textContent=''
 const slots=goggles()?Object.keys(SIX).map(id=>A.find(a=>a.id===id)||{id,label:SIX[id],gone:true}).concat(A.filter(a=>!(a.id in SIX))):A
 for(const a of slots){const v=a.gone?null:got(a,s),b=document.createElement('button'),on=a===A0(),f=!a.gone&&fresh(a);b.dataset.id=a.id;b.setAttribute('role','tab');b.setAttribute('aria-selected',on);b.className='ant'+(on?' on':'')+(f?' now':'');b.disabled=!!a.gone
  b.innerHTML='<b>'+esc(a.label.split(' (')[0])+'</b><span>'+(a.gone?'–':!sigs.length&&a.now?'no signal':v&&v.snr>1?dbs(v.level)+' dBFS':'too weak')+'</span><small>'+(a.gone?(watching?'not received yet':'not in this recording'):f?(watching?'receiving now':'recorded')+(v?.best&&a.now?' · <em>strongest</em>':''):'last heard '+ago(a.when))+'</small>'
  if(!a.gone)b.onclick=()=>show(A.indexOf(a));T.append(b);if(keep===a.id)b.focus()}
 $('antnote').textContent=(goggles()?'The goggles have six antennas but only four receivers: the two in the middle, and on each side the fold-out or the headband. ':'')+(live.length?live.length+' antennas '+(watching?'received at the same moment':'recorded at the same moment')+'.':watching?'No new recording is coming in.':'')+(A.some(a=>!a.now)?' The others show their own last recording and are left out when the strongest is chosen.':'')
 const Q=$('antsig');Q.hidden=sigs.length<2;Q.textContent='';for(const [i,q] of sigs.entries())Q.add(new Option(sigName(q),i,false,q===s));$('antone').textContent=sigs.length===1?sigName(s):''
 if(S?.phase||!s){$('antcmp').innerHTML='<p class="dim">'+(S?.phase?'This recording keeps only the phase, so strengths cannot be compared.':'No signal stands out on any antenna.')+'</p>';return}
 const lv=A.map(a=>got(a,s)).filter(v=>v&&v.snr>1).map(v=>DB(v.level)),hi=Math.max(...lv),lo=Math.min(hi-20,Math.min(...lv)-3)
 const cell=(l,t)=>'<td data-l="'+l+'">'+t+'</td>'
 $('antcmp').innerHTML='<table class="cmp"><thead><tr>'+['Antenna','Strength','To the strongest','Over the noise','Frequency','PRF','PRI','Pulse width','Modulation (guess)'].map(t=>'<th>'+t+'</th>').join('')+'</tr></thead><tbody>'+[...A].sort((a,b)=>b.now-a.now||(DB(got(b,s)?.level||0)-DB(got(a,s)?.level||0))).map(a=>{const v=got(a,s),ok=v&&v.snr>1,g=ok?v.g:null,f=g?facts(g,a.src):null,best=a.now&&v?.best,L=ok?DB(v.level):0,cl=a.clip>1e-4
  return '<tr class="'+(best?'best':'')+(fresh(a)?'':' old')+'"><td>'+esc(a.label)+'<small>'+(best?'<em>strongest</em>':fresh(a)?'':'last heard '+ago(a.when))+(cl?' overloaded in '+(a.clip*100).toFixed(1)+' %':'')+'</small></td>'
  +cell('Strength',ok?'<span class="bar"><i style="width:'+Math.max(2,(L-lo)/(hi-lo)*100).toFixed(1)+'%"></i></span>'+L.toFixed(1)+' dBFS':'not heard')
  +cell('To the strongest',ok&&a.now&&v.top?(best?'–':(L-DB(v.top)).toFixed(1)+' dB'):'–')+cell('Over the noise',ok?v.snr.toFixed(0)+' dB':'–')
  +(f?cell('Frequency',f.freq)+cell('PRF',g.steady?'continuous':f.prf)+cell('PRI',f.pri)+cell('Pulse width',f.pw)+cell('Modulation (guess)',esc(g.mod.name)):'<td colspan="5" class="dim" data-l="Readings">'+(ok?'too weak to measure on this antenna alone':'–')+'</td>')+'</tr>'}).join('')+'</tbody></table>'}
async function show(i){if(i===cur||!A[i])return;const o=A0();cur=i;const a=A0();if(!(a.when===o.when))V=[0,a.E.env.length*a.E.dt];if(!a.now||!o.now)mrange=null
 S=a.src;E=a.E;M=a.M;wf=spec=null;at=null;const g=gen;head();cards();table();antennas();draw();await view(g);if(mark!=null&&!(await setMark(mark,true)))mark=null}
$('antsig').onchange=()=>{const s=sigs[+$('antsig').value];pick={c:s.fc+s.g.band.centre,pw:s.g.pw};antennas()}
setInterval(()=>{if(watching&&many())antennas()},1000)
let mark=null,at=null,onNew=()=>{},onShow=()=>{},onMove=()=>{},last=0;const pg=t=>f=>{const n=Date.now();if(n-last>150){last=n;busy(t+' '+Math.round(f*100)+' %')}}

async function open(list,over={}){
 const g=++gen;note('');files=list;const js=list.filter(f=>/\.json$/i.test(f.name)),d=list.filter(f=>!/\.json$/i.test(f.name)).sort((a,b)=>a.name.localeCompare(b.name,undefined,{numeric:true}))
 if(!d.length)throw Error('Choose the recording itself, not only its .json.')
 const f=d[0],ext=f.name.split('.').pop().toLowerCase();let c={fs:0,fc:0,note:''}
 if(js.length)try{c=sidecar(JSON.parse(await js[0].text()))}catch(e){note('The .json could not be read: '+e.message)}
 if(over.fc!=null)c.fc=over.fc;let src,pair=null
 busy('Opening '+f.name)
 if(ext==='iqp')src=await openIqp(d,c.fc,pg('Reading frames'))
 else{const guess=/(\d+(?:\.\d+)?)\s*(?:msps|ms\/s)/i.exec(f.name),rate=over.fs||c.fs||(guess?+guess[1]*1e6:0),type=over.type||(TYPES[ext]?ext:ext==='npy'?'cf32':'cs16')
  if(!rate)note('No .json with it, so the sample rate is not known. I used 40 MS/s. Set the right one above and press Apply: every width and time depends on it.')
  src=ext==='npy'?await openNpy(f,rate||40e6,c.fc):await openRaw(f,type,rate||40e6,c.fc);src.raw=ext!=='npy'
  // Open58 with two antennas: NAME.cs16 and NAME-b.cs16
  if(src.raw){const stem=f.name.replace(/(-b)?\.[^.]+$/,''),a=d.find(x=>x.name===stem+'.'+ext),b=d.find(x=>x.name===stem+'-b.'+ext);if(a&&b){pair=b;src=await openRaw(a,type,rate||40e6,c.fc);const s=await openRaw(b,type,rate||40e6,c.fc);src.n=s.n=Math.min(src.n,s.n);src.raw=s.raw=true;src.ants=[src,s];src.ab=true}}}
 if(!src.fc)note([$('notice').textContent,'The middle frequency is not known, so frequencies are shown from the middle of the recording.'].filter(Boolean).join('\n'))
 if(c.note)note([$('notice').textContent,c.note].filter(Boolean).join('\n'))
 src.names=c.names;src.when=over.when;src.late=over.late
 if(d.length>(pair?2:1)&&ext!=='iqp')note('Several recordings chosen: showing '+f.name+'.')
 await load(src,(ext==='iqp'?d:pair?[d.find(x=>!/-b\.[^.]+$/.test(x.name)),pair]:[f]).map(x=>x.name).join(' + '),g)
}
async function load(src,n,g=++gen){
 if(!(src.n>256))throw Error('The recording is empty or too short.')
 const L=name4(src,src.names),when=src.when||Date.now();for(const [i,a] of L.entries()){a.E=await envelope(a.src,pg('Reading'+(L.length>1?' '+a.label.split(' (')[0]:'')));if(g!==gen)return;a.k=i;a.name=n;a.now=true;a.when=when;a.late=!!src.late;a.clip=a.E.clip}
 const q=await judge(L,null,g);if(!q)return
 const before=watching&&A0()?.id;name=n;mrange=null;sigs=q
 if(watching)for(const o of A)if(!L.some(a=>a.id===o.id)&&(o.id in SIX)&&L.some(a=>a.id in SIX))L.push({...o,now:false})
 for(const a of L)if(a.now)a.shown=Date.now();A=L;const stay=A.findIndex(a=>a.id===before),b=stay>=0?stay:Math.max(0,chosen()?.best??0);cur=b;const a=A0();if(!watching)onNew()
 if(!a.now){head();antennas();busy('');return}   // looking at an antenna that this recording does not have: leave its charts
 S=a.src;E=a.E;M=a.M;V=[0,E.env.length*E.dt];mark=null;at=null;wf=null;spec=null;cards();table()
 $('report').hidden=false;onShow();$('fc').value=+(S.fc/1e6).toFixed(3);$('fs').value=+(S.fs/1e6).toFixed(3);$('type').disabled=!S.raw;if(TYPES[S.type])$('type').value=S.type;$('fs').disabled=/^iqp|made/.test(S.type)
 head();antennas();busy('')
 const w=[],who=many()?a=>a.label.split(' (')[0]+': ':()=>'';for(const a of A)if(a.now&&a.clip>1e-4)w.push(who(a)+'The receiver was overloaded in '+(a.clip*100).toFixed(2)+' % of the samples. Strength and width are not reliable; move away or lower the gain.');if(S.phase)w.push('This recording keeps only the phase, so strength means nothing in it.')
 if(w.length)note([$('notice').textContent,...w].filter(Boolean).join('\n'))
 await view(g)
}
function head(){$('title').textContent=A0().name+(many()?' · '+A0().label:'');$('sub').textContent=tm(S.n/S.fs)+' long · sees '+mhz(S.fs)+' MHz at once'+(S.fc?' ('+mhz(S.fc-S.fs/2)+' to '+mhz(S.fc+S.fs/2)+' MHz)':'')+' · '+S.type+(S.miss?' · frames missing':'')+(A0().now?'':' · an earlier recording, '+ago(A0().when))}
// measure every antenna of one recording, then set them side by side. Changes nothing until all is done
async function judge(L,range,g){const o={join:Math.max(0,+$('join').value||0)*1e-6,...(range?{t0:range[0],t1:range[1]}:{})},R=[]
 for(const a of L){const w=L.length>1?a.label.split(' (')[0]+', ':'';busy('Measuring '+w);await tick();R.push(await measure(a.src,a.E,o,t=>busy('Measuring '+w+t)));if(g!==gen)return null}
 const q=L.length>1?await across(L.map((a,i)=>({src:a.src,E:a.E,M:R[i],clip:a.clip}))):[];if(g!==gen)return null
 for(const s of q)s.fc=L[0].src.fc;L.forEach((a,i)=>{a.M=R[i];a.sigs=q});return q}
async function remeasure(g=gen){const a=A0(),L=a.now?A.filter(x=>x.now):[a],q=await judge(L,mrange,g);if(!q)return;if(a.now)sigs=q;M=A0().M;cards();table();antennas();if(wf)draw();busy('')}
function facts(g,src=S){const c=src.fc+g.band?.centre,p=!g.steady
 return {freq:g.band?(src.fc?mhz(c):(c>=0?'+':'')+mhz(c))+' MHz':'–',width:g.band?mhz(g.band.width)+' MHz':'–',prf:p&&g.pri?(1/g.pri).toFixed(1)+' /s':'–',pri:p&&g.pri?tm(g.pri):'–',pw:p?tm(g.pw):'–'}}
function cards(){
 const R=$('sigs');R.textContent=''
 if(M.none){R.innerHTML='<div class="card">No signal stands out from the noise'+(mrange?' in the part shown':'')+'.</div>';return}
 for(const [i,g] of M.groups.entries()){
  const f=facts(g),m=g.mod,d=document.createElement('div');d.className='sig'
  const cell=(l,v,s)=>'<div><small>'+l+'</small><b>'+esc(v)+'</b><small>'+esc(s||'')+'</small></div>'
  const p=!g.steady,cont='continuous, no pulses'
  d.innerHTML='<div class="top"><span class="key" style="background:'+COL[i]+'"></span><strong>Signal '+(i+1)+'</strong><span class="dim">'+esc((p?g.n+(g.pw==null?' cut-off':'')+' pulse'+(g.n==1?'':'s'):cont)+(S.phase?'':' · '+dbs(g.level)+' dBFS'+((p?g.snr:M.snr)!=null?', '+(p?g.snr:M.snr).toFixed(0)+' dB over the noise':''))+(g.band?.edge?' · reaches the edge of the recording, so it may be wider':''))+'</span></div>'
  +cell('Frequency',f.freq,'width '+f.width+(g.band?.w99?' (99 %)':''))
  +cell('PRF',p?f.prf:'–',p?(g.pri?'pulses per second':'needs two whole pulses'):cont)
  +cell('PRI',p?f.pri:'–',p?(g.type||'')+(g.missed?', '+g.missed+' missing':''):cont)
  +cell('Pulse width',p?f.pw:'–',p?(g.duty?'on '+(g.duty*100).toFixed(0)+' % of the time':''):cont)
  +cell('Modulation type',m.name,'best guess, '+m.sure+' confidence')
  +cell(m.tu?'Carriers':m.sweep?'Sweep':'Why',m.tu?(m.spacing/1e3).toFixed(2)+' kHz apart':m.sweep?mhz(m.sweep)+' MHz':' ',m.tu?'about '+m.carriers+', symbol '+tm(m.ts):m.why)
  if(m.why)d.title=m.why;R.append(d)}
 if(M.multi){const p=document.createElement('p');p.className='dim';p.style.marginBottom='12px';p.textContent='Signals on '+M.pieces+' separate parts of the band were measured one by one.'+(M.cutShort?' Only the first 0.3 seconds were used; zoom in and press Measure for another part.':'')+(M.left?' '+M.left+' weaker parts were left out.':'');R.append(p)}
 if(M.more){const p=document.createElement('p');p.className='dim';p.textContent='And '+M.more+' more kinds of pulse, only in the pulse list.';R.append(p)}
}
function table(){const L=M.pulses;$('ptitle').textContent=L.length?L.length+' pulses':'No pulses';$('ptable').innerHTML=L.length?'<table><tr><th>Start</th><th>Signal</th><th>Pulse width</th><th>Since the one before of this kind</th><th>Strength, dBFS</th></tr>'+L.slice(0,500).map((p,i)=>{const q=p.g>=0&&!p.cut?M.groups[p.g].p:null,k=q?q.indexOf(p):-1;return '<tr><td>'+tm(p.t0)+'</td><td>'+(p.g>=0&&p.g!=null?p.g+1:'–')+'</td><td>'+tm(p.pw)+(p.cut?' (cut off)':'')+'</td><td>'+(k>0?tm(p.t0-q[k-1].t0):'–')+'</td><td>'+dbs(p.level)+'</td></tr>'}).join('')+'</table>'+(L.length>500?'<p class="dim">The first 500 of '+L.length+'. Save the list for all.</p>':''):''}

// ---------- the marker: one moment, one spectrum of its own
async function setMark(t,quiet){if(!S)return false;const T=E.env.length*E.dt;if(!(t>=0&&t<=T)){return false}mark=t;$('mark').value=+(t*1e3).toFixed(4);$('slide').value=T?t/T*1e4:0
 const my=setMark.n=(setMark.n||0)+1,g=gen,n=Math.min(+$('nfft').value,1<<Math.floor(Math.log2(Math.max(256,S.n)))),s=Math.round(Math.max(0,Math.min(S.n-n,t*S.fs-n/2)));draw();if(!quiet)onMove(t)
 const p=await spectrum(S,[[s,s+n]],n,1);if(my!==setMark.n||g!==gen)return true;at=p;$('marktext').textContent=p?'strongest at '+mhz(S.fc+(p.indexOf(Math.max(...p))/n-.5)*S.fs)+' MHz, '+(n/S.fs*1e6).toFixed(1)+' µs around the marker':'samples are missing here';draw();return true}
// ---------- charts
const L=58,PR=8
function ctx(id){const c=$(id),r=Math.min(2,devicePixelRatio||1),w=c.clientWidth,h=c.clientHeight;if(c.width!==Math.round(w*r)||c.height!==Math.round(h*r)){c.width=Math.round(w*r);c.height=Math.round(h*r)}const x=c.getContext('2d');x.setTransform(r,0,0,r,0,0);x.clearRect(0,0,w,h);x.font='12px Segoe UI,system-ui,sans-serif';x.lineWidth=1;return {x,w,h}}
const steps=(a,b,n)=>{const r=(b-a)/n,p=10**Math.floor(Math.log10(r)),s=[1,2,5,10].find(k=>k*p>=r)*p,o=[];for(let v=Math.ceil(a/s)*s;v<=b+s*1e-6;v+=s)o.push(+v.toPrecision(12));return o}
async function view(g=gen){ // waterfall and spectrum for what is shown
 const my=view.n=(view.n||0)+1,ok=()=>g===gen&&my===view.n,n0=+$('nfft').value,[t0,t1]=V,a=t0*S.fs,b=t1*S.fs,W=Math.max(100,Math.min(1300,$('cw').clientWidth-L-PR)|0),col=(b-a)/W,nfft=Math.min(n0,1<<Math.floor(Math.log2(Math.max(256,S.n)))),R=Math.max(1,Math.min(col>nfft?4:1,4)),w=hann(nfft),K=w.reduce((s,v)=>s+v*v,0)*nfft
 const D=new Float32Array(W*nfft).fill(NaN),on=new Float64Array(nfft),off=new Float64Array(nfft),mx=new Float64Array(nfft);let no=0,nq=0;const P=M.spans.map(s=>({t0:s[0],t1:s[1]}));let pi=0
 for(let c=0;c<W;c++){
  let k0=0;for(let r=0;r<R;r++){
   const at=Math.max(0,Math.min(S.n-nfft,Math.round(a+(c+(r+.5)/R)*col-nfft/2))),x=await S.read(at,nfft);if(x.bad&&x.bad.includes(1))continue
   const re=new Float64Array(nfft),im=new Float64Array(nfft);for(let i=0;i<nfft;i++){re[i]=x.re[i]*w[i];im[i]=x.im[i]*w[i]}fft(re,im);k0++
   const ta=at/S.fs,tb=(at+nfft)/S.fs;while(pi<P.length&&P[pi].t1<=ta)pi++;while(pi>0&&P[pi-1].t1>ta)pi--;const hit=(pi<P.length&&P[pi].t0<tb),full=(pi<P.length&&P[pi].t0<=ta&&P[pi].t1>=tb)
   if(full)no++;else if(!hit)nq++
   for(let i=0;i<nfft;i++){const j=(i+nfft/2)%nfft,p=(re[i]*re[i]+im[i]*im[i])/K;D[c*nfft+j]=(k0>1?D[c*nfft+j]:0)+p;if(p>mx[j])mx[j]=p;if(full)on[j]+=p;else if(!hit)off[j]+=p}}
  if(k0)for(let j=0;j<nfft;j++)D[c*nfft+j]/=k0
  if(c%64===63){await tick();if(!ok())return}}
 const all=[];for(let i=0;i<D.length;i+=Math.ceil(D.length/40000)|1)if(D[i]===D[i]&&D[i]>0)all.push(D[i])
 const lo=DB(quant(all,.3)),hi=Math.max(lo+15,DB(quant(all,.998))),ramp=[[10,16,24],[14,61,126],[35,112,205],[81,156,237],[157,200,247],[240,247,255]]
 const c=document.createElement('canvas'),H=Math.min(nfft,512),q=nfft/H;c.width=W;c.height=H;const x=c.getContext('2d'),I=x.createImageData(W,H)
 for(let y=0;y<H;y++)for(let i=0;i<W;i++){let v=0;for(let k=0;k<q;k++)v=Math.max(v,D[i*nfft+nfft-1-(y*q+k)]);const o=(y*W+i)*4;if(D[i*nfft]!==D[i*nfft]){I.data.set([70,60,40,255],o);continue}const u=Math.max(0,Math.min(.9999,(DB(v)-lo)/(hi-lo)))*5,f=u|0,z=u-f;for(let k=0;k<3;k++)I.data[o+k]=ramp[f][k]*(1-z)+ramp[f+1][k]*z;I.data[o+3]=255}
 x.putImageData(I,0,0);if(!ok())return;wf={c,t:[...V]};spec={on:no?on.map(v=>v/no):null,off:nq?off.map(v=>v/nq):null,mx,nfft};draw()
}
function xt(x,w){return V[0]+(x-L)/(w-L-PR)*(V[1]-V[0])}
function draw(){if(!S||!M)return;level();fall();spect()}
function taxis(x,w,h){const s=V[1]-V[0],u=s>=2?[1,'s']:s>=2e-3?[1e3,'ms']:[1e6,'µs'];x.textAlign='center';for(const v of steps(V[0]*u[0],V[1]*u[0],w/130)){const p=L+(v/u[0]-V[0])/s*(w-L-PR);x.fillStyle='#9daec4';if(p<w-24)x.fillText(v+' '+u[1],p,h-4);x.strokeStyle='#1c2836';x.beginPath();x.moveTo(p,4);x.lineTo(p,h-18);x.stroke()}}
function level(){const {x,w,h}=ctx('cl'),H=h-20,W=w-L-PR,e=E.env,a=V[0]/E.dt,s=(V[1]-V[0])/E.dt/W,lo=[],hi=[];let mn=1e9,mx=-1e9
 for(let i=0;i<W;i++){let p=Infinity,q=-Infinity;const u=Math.floor(a+i*s),v=Math.max(u+1,Math.floor(a+(i+1)*s));for(let k=u;k<v&&k<e.length;k++){const z=e[k];if(z<p)p=z;if(z>q)q=z}lo.push(q>=0?DB(p):NaN);hi.push(q>=0?DB(q):NaN);if(q>=0){mn=Math.min(mn,Math.max(DB(p),-120));mx=Math.max(mx,DB(q))}}
 if(!(mx>mn))mx=mn+1;mn-=3;mx+=3;if(mx-mn<12)mn=mx-12;if(M.multi)mn-=(mx-mn)*.07*M.pieces;const Y=v=>4+(mx-v)/(mx-mn)*(H-4);taxis(x,w,h);x.textAlign='right';for(const v of steps(mn,mx,4)){x.fillStyle='#9daec4';x.fillText(v+' dB',L-6,Y(v)+4);x.strokeStyle='#1c2836';x.beginPath();x.moveTo(L,Y(v));x.lineTo(w-PR,Y(v));x.stroke()}
 x.fillStyle='#8094ab';for(let i=0;i<W;i++)if(hi[i]===hi[i]){const t=Y(hi[i]);x.fillRect(L+i,t,1,Math.max(1.5,Y(Math.max(lo[i],mn))-t))}
 for(const p of M.pulses){if(p.t1<V[0]||p.t0>V[1])continue;const row=M.multi?p.piece*7:0,A=L+Math.max(0,(p.t0-V[0])/(V[1]-V[0]))*W,B=L+Math.min(1,(p.t1-V[0])/(V[1]-V[0]))*W;x.fillStyle=p.g>=0&&p.g!=null?COL[p.g]:'#66788c';x.fillRect(A,H-5-row,Math.max(1.5,B-A-(B-A>6?2:0)),5);if(B-A>16&&p.g>=0&&!M.multi){x.textAlign='center';x.fillStyle='#edf3fc';x.fillText(p.g+1,(A+B)/2,H-9)}}
 if(M.multi)for(const [i,g] of M.groups.entries())if(g.steady){const A=L+Math.max(0,(g.whole[0]-V[0])/(V[1]-V[0]))*W,B=L+Math.min(1,(g.whole[1]-V[0])/(V[1]-V[0]))*W;x.fillStyle=COL[i];if(B>A)x.fillRect(A,H-5-g.piece*7,B-A,5)}
 if(M.thr&&isFinite(M.thr)){const y=Y(DB(M.thr));x.strokeStyle='#9daec4';x.setLineDash([4,4]);x.beginPath();x.moveTo(L,y);x.lineTo(w-PR,y);x.stroke();x.setLineDash([])}
 cross(x,'t',w,H)}
function fall(){const {x,w,h}=ctx('cw'),H=h-20,W=w-L-PR;taxis(x,w,h);if(wf&&wf.t[0]===V[0]&&wf.t[1]===V[1]){x.imageSmoothingEnabled=false;x.drawImage(wf.c,L,4,W,H-4)}else{x.fillStyle='#9daec4';x.textAlign='center';x.fillText('drawing…',w/2,h/2)}
 const a=S.fc/1e6-S.fs/2e6,b=S.fc/1e6+S.fs/2e6;x.textAlign='right';x.fillStyle='#9daec4';for(const v of steps(a,b,6)){const y=4+(b-v)/(b-a)*(H-4);x.fillText(v,L-6,Math.min(H,Math.max(12,y+4)))}cross(x,'tf',w,H)}
function spect(){const {x,w,h}=ctx('cs'),H=h-20,W=w-L-PR;if(!spec)return;const a=S.fc/1e6-S.fs/2e6,b=S.fc/1e6+S.fs/2e6,sets=[[spec.mx,'#e76624'],[spec.on,'#338ced'],[spec.off,'#00a888'],[mark==null?null:at,'#edf3fc']].filter(s=>s[0]);$('lq').hidden=!spec.off;$('lm').hidden=mark==null
 let mn=1e9,mx=-1e9;for(const [s] of sets){const l=[...s].filter(v=>v>0).map(DB);mn=Math.min(mn,quant(l,.02));mx=Math.max(mx,...l)}if(!(mx>mn))return;mn-=4;mx+=4
 const Y=v=>4+(mx-Math.max(mn,v))/(mx-mn)*(H-4),X=f=>L+(f-a)/(b-a)*W;x.textAlign='right';for(const v of steps(mn,mx,5)){x.fillStyle='#9daec4';x.fillText(v+' dB',L-6,Y(v)+4);x.strokeStyle='#1c2836';x.beginPath();x.moveTo(L,Y(v));x.lineTo(w-PR,Y(v));x.stroke()}
 x.textAlign='center';for(const v of steps(a,b,w/110)){x.fillStyle='#9daec4';if(X(v)<w-30&&X(v)>L+10)x.fillText(v+(S.fc?'':' MHz'),X(v),h-4)}
 if(!M.none)M.groups.forEach((g,i)=>{if(!g.band||(!g.steady&&!g.p.some(p=>p.t1>V[0]&&p.t0<V[1])))return;const A=X((S.fc+g.band.lo)/1e6),B=X((S.fc+g.band.hi)/1e6),y=8+i*7;x.fillStyle=COL[i];x.fillRect(A,y,Math.max(3,B-A),3);x.fillStyle='#edf3fc';x.textAlign='left';x.fillText(i+1,Math.min(w-20,B+5),y+6)})
 for(const [s,c] of sets){x.strokeStyle=c;x.lineWidth=s===at?1:2;x.lineJoin='round';x.beginPath();const n=s.length,q=Math.max(1,n/W);for(let i=0;i<n;i+=q){let v=0,c=0;for(let k=Math.floor(i);k<Math.max(Math.floor(i)+1,i+q)&&k<n;k++){v=s===spec.mx?Math.max(v,s[k]):v+s[k];c++}if(s!==spec.mx)v/=c;const px=X(a+(i+.5)/n*(b-a));i?x.lineTo(px,Y(DB(v))):x.moveTo(px,Y(DB(v)))}x.stroke()}x.lineWidth=1;cross(x,'f',w,H)}
function cross(x,k,w,H){if(k!=='f'&&mark!=null&&mark>=V[0]&&mark<=V[1]){const p=L+(mark-V[0])/(V[1]-V[0])*(w-L-PR);x.fillStyle='#edf3fc';x.fillRect(p-.75,4,1.5,H-4);x.beginPath();x.moveTo(p-6,2);x.lineTo(p+6,2);x.lineTo(p,11);x.fill()}if(!hover)return;x.strokeStyle='#edf3fc';x.globalAlpha=.6;x.beginPath();if(k!=='f'&&hover.t!=null){const p=L+(hover.t-V[0])/(V[1]-V[0])*(w-L-PR);x.moveTo(p,4);x.lineTo(p,H)}if(k==='f'&&hover.f!=null){const p=L+(hover.f/S.fs+.5)*(w-L-PR);x.moveTo(p,4);x.lineTo(p,H)}if(k==='tf'&&hover.f!=null){const y=4+(.5-hover.f/S.fs)*(H-4);x.moveTo(L,y);x.lineTo(w-PR,y)}x.stroke();x.globalAlpha=1}
let drag=null
for(const id of ['cl','cw','cs']){const c=$(id)
 c.onpointermove=e=>{if(!S)return;const r=c.getBoundingClientRect(),x=e.clientX-r.left,y=e.clientY-r.top,w=r.width,H=r.height-20;hover={};if(id!=='cs')hover.t=Math.min(V[1],Math.max(V[0],xt(x,w)));if(id==='cw')hover.f=Math.max(-.5,Math.min(.5,.5-(y-4)/(H-4)))*S.fs;if(id==='cs')hover.f=Math.max(-.5,Math.min(.5,(x-L)/(w-L-PR)-.5))*S.fs
  let t='';if(hover.t!=null){const v=E.env[Math.min(E.env.length-1,Math.floor(hover.t/E.dt))],on=M.pulses.filter(p=>p.t0<=hover.t&&p.t1>=hover.t&&(hover.f==null||!(p.g>=0)||(hover.f>=M.groups[p.g].band?.lo&&hover.f<=M.groups[p.g].band?.hi))),p=on.length===1?on[0]:null;t='time '+tm(hover.t)+'  strength '+(v===v?dbs(v)+' dBFS':'missing')+(p?'  pulse '+tm(p.pw)+(p.g>=0?' (signal '+(p.g+1)+')':''):'')}if(hover.f!=null)t+=(t?'  ':'')+'frequency '+mhz(S.fc+hover.f)+' MHz';if(id==='cs'&&spec){const i=Math.min(spec.nfft-1,Math.floor((hover.f/S.fs+.5)*spec.nfft));t+='  highest '+dbs(spec.mx[i])+(spec.on?'  average '+dbs(spec.on[i]):'')+(spec.off?'  between pulses '+dbs(spec.off[i]):'')}
  if(drag&&drag.id===id&&Math.abs(x-drag.x)>4)t='from '+tm(Math.min(drag.t,hover.t))+', '+tm(Math.abs(hover.t-drag.t))+' long'
  $('read').textContent=t;draw();if(drag&&drag.id===id){const q=c.getContext('2d');q.fillStyle='#edf3fc30';q.fillRect(Math.min(x,drag.x),4,Math.abs(x-drag.x),H-4)}}
 c.onpointerleave=()=>{hover=null;draw()}
 if(id!=='cs'){c.onpointerdown=e=>{if(!S)return;const x=e.clientX-c.getBoundingClientRect().left;drag={id,x,t:xt(x,c.clientWidth)};c.setPointerCapture(e.pointerId)}
  c.onpointerup=e=>{if(!drag)return;const x=e.clientX-c.getBoundingClientRect().left,d=drag;drag=null;if(Math.abs(x-d.x)>4)go(Math.min(d.t,xt(x,c.clientWidth)),Math.max(d.t,xt(x,c.clientWidth)));else setMark(Math.max(V[0],Math.min(V[1],d.t)))};c.onpointercancel=()=>{drag=null;draw()};c.ondblclick=()=>go(0,1e9)}}
function go(a,b){const T=E.env.length*E.dt,min=Math.min(T,256/S.fs);let s=Math.max(min,Math.min(T,b-a));a=Math.max(0,Math.min(T-s,a));V=[a,a+s];draw();view()}
const zoom=k=>{const m=(V[0]+V[1])/2,s=(V[1]-V[0])*k/2;go(m-s,m+s)}
$('all').onclick=()=>go(0,1e9);$('in').onclick=()=>zoom(.5);$('out').onclick=()=>zoom(2);$('left').onclick=()=>{const s=(V[1]-V[0])/2;go(V[0]-s,V[1]-s)};$('right').onclick=()=>{const s=(V[1]-V[0])/2;go(V[0]+s,V[1]+s)}
const safe=f=>async(...a)=>{try{await f(...a)}catch(e){busy('');note(e.message);console.error(e)}}
$('meas').onclick=safe(async()=>{const T=E.env.length*E.dt;mrange=V[0]>0||V[1]<T?[...V]:null;await remeasure();await view()});$('join').onchange=safe(async()=>{if(S){await remeasure();await view()}});$('nfft').onchange=()=>{if(S){view();if(mark!=null)setMark(mark,true)}}
$('mark').onchange=()=>setMark(+$('mark').value/1e3);$('slide').oninput=()=>E&&setMark(+$('slide').value/1e4*E.env.length*E.dt)
const nudge=k=>{const n=+$('nfft').value/S.fs;setMark(Math.max(0,Math.min(E.env.length*E.dt,(mark??V[0])+k*n)))};$('mprev').onclick=()=>S&&nudge(-1);$('mnext').onclick=()=>S&&nudge(1)
$('apply').onclick=safe(async()=>{const fc=+$('fc').value*1e6,fs=+$('fs').value*1e6;if(!(fs>0))throw Error('Give a sample rate above zero.');if(!files.length){for(const a of A)a.src.fc=fc;for(const s of sigs)s.fc=fc;head();cards();antennas();draw();return}await open(files,{fc,fs,type:$('type').value});})
const demoLoad=safe(async()=>{stop();files=[];note('');busy('Making the demo');await tick();await load(demo(),'Demo: a made-up signal, not a real one')})
let rs;addEventListener('resize',()=>{clearTimeout(rs);rs=setTimeout(()=>{if(S){draw();view()}},200)})

// ---------- live: a folder that a recorder keeps filling with short recordings
function stop(){watching=false;if(many())antennas();$('live').textContent='Watch live folder'}
$('live').onclick=safe(async()=>{if(watching){stop();return}if(!window.showDirectoryPicker)throw Error('This browser cannot watch a folder. Use Edge or Chrome on a computer.')
 let dir;try{dir=await showDirectoryPicker({mode:'read'})}catch(e){if(e.name==='AbortError')return;throw e}
 watching=true;seen=[];A=[];cur=0;sigs=[];pick=null;$('live').textContent='Stop watching';busy('Waiting for the first recording…');watch(dir)})
async function watch(dir){let done='';while(watching){try{
  let best=null;for await(const [n,h] of dir.entries())if(h.kind==='file'&&/\.json$/i.test(n)){const f=await h.getFile();if(!best||f.lastModified>best.m)best={n,m:f.lastModified,f}}
  const key=best&&best.n+best.m;if(best&&key!==done){done=key;const stem=best.n.replace(/\.json$/i,''),L=[];for(const e of ['.iqp','.cs16','-b.cs16'])try{const f=await(await dir.getFileHandle(stem+e)).getFile();L.push(f.size<67108864?new File([await f.arrayBuffer()],f.name):f)}catch(e){if(e.name!=='NotFoundError')throw e}
   if(!L.length)throw Error('no .iqp or .cs16 beside '+best.n);await open(L[0].name.endsWith('.iqp')?[L[0],best.f]:[...L,best.f],{when:best.m,late:Date.now()-best.m>10000});if(!watching)break;remember()}
 }catch(e){if(!/NotFound|NotReadable/.test(e.name))note('Live: '+e.message)}await new Promise(r=>setTimeout(r,300))}}
function remember(){const now=new Set,L=many()?sigs.map(s=>({g:s.g,fc:s.fc,ant:s.best>=0?A.find(a=>a.now&&a.k===s.best)?.label.split(' (')[0]:null})):M.none?[]:M.groups.map(g=>({g,fc:S.fc}));for(const {g,fc,ant} of L){if(!g.band)continue;const c=fc+g.band.centre,o=seen.find(o=>Math.abs(o.c-c)<Math.max(1e6,g.band.width*.15)&&Math.abs(o.w-g.band.width)<.3*o.w+2e5&&o.mod===g.mod.name);if(o){if(!now.has(o))o.n++;now.add(o);o.last=new Date;if(g.level>o.level){o.level=g.level;o.g=g;o.ant=ant}}else{const q={c,w:g.band.width,mod:g.mod.name,g,ant,level:g.level,n:1,first:new Date,last:new Date};seen.push(q);now.add(q)}}
 seen.sort((a,b)=>b.level-a.level);$('seenbox').hidden=!seen.length;$('seenbox').open=true;const by=seen.some(o=>o.ant);$('seen').innerHTML='<table><tr><th>Frequency</th><th>Width</th><th>Modulation (guess)</th><th>PRF</th><th>PRI</th><th>Pulse width</th><th>Strongest, dBFS</th>'+(by?'<th>On antenna</th>':'')+'<th>Times seen</th><th>Last</th></tr>'+seen.slice(0,60).map(o=>'<tr><td>'+mhz(o.c)+' MHz</td><td>'+mhz(o.w)+' MHz</td><td>'+esc(o.mod)+'</td><td>'+(o.g.pri?(1/o.g.pri).toFixed(1)+' /s':'–')+'</td><td>'+(o.g.pri?tm(o.g.pri):'–')+'</td><td>'+(o.g.pw?tm(o.g.pw):'–')+'</td><td>'+dbs(o.level)+'</td>'+(by?'<td>'+esc(o.ant||'–')+'</td>':'')+'<td>'+o.n+'</td><td>'+o.last.toLocaleTimeString()+'</td></tr>').join('')+'</table>'}

// ---------- saving
function save(b,n){const a=document.createElement('a');a.href=URL.createObjectURL(b);a.download=n;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),5000)}
const base=()=>A0().name.split(' + ')[0].replace(/^Demo.*/,'demo').replace(/\.[^.]+$/,'').replace(/[^\w.-]+/g,'_')+(many()?'_'+A0().id.replace(/[^\w.-]+/g,'_'):'')
$('csv').onclick=()=>save(new Blob(['start_us,width_us,signal,whole,level_dbfs\n'+M.pulses.map(p=>[(p.t0*1e6).toFixed(1),(p.pw*1e6).toFixed(1),p.g>=0?p.g+1:'',p.cut?0:1,dbs(p.level)].join()).join('\n')+'\n']),base()+'_pulses.csv')
function tgbbText(){ // format tgbb-0.2, one step every 20 ms (1 ms for short recordings)
 const T=E.env.length*E.dt,st=T>2?20:1,q=s=>/[",\n]/.test(s)?'"'+s.replace(/"/g,'""')+'"':s,o=['t_ms,kind,name,value,unit,status,source,age_ms'],r=(t,k,n,v,u='',s='recorder',a='')=>o.push([t,k,n,q(String(v)),u,'ok',s,a].join())
 for(const [k,v] of [['schema','tgbb-0.2'],['session',[...crypto.getRandomValues(new Uint8Array(6))].map(b=>b.toString(16).padStart(2,'0')).join('')],['model','radio recording'],['firmware','unknown'],['recorder','black-hole-analyzer-0.4'],['time_base','recording_start']])r(0,'meta',k,v)
 r(0,'event','start','recording');const m=(n,v,u)=>r(0,'metric',n,v,u,'pc_adapter',0)
 if(!M.none)M.groups.forEach((g,i)=>{const p='air'+(i+1)+'_';if(g.band){m(p+'centre',((S.fc+g.band.centre)/1e6).toFixed(3),'MHz');m(p+'width',(g.band.width/1e6).toFixed(3),'MHz')}if(g.pri){m(p+'pri',(g.pri*1e3).toFixed(4),'ms');m(p+'prf',(1/g.pri).toFixed(2),'Hz')}if(g.pw)m(p+'pulse_width',(g.pw*1e3).toFixed(4),'ms');m(p+'modulation_guess',g.mod.name+' ('+g.mod.sure+')','')})
 if(many()){r(0,'meta','antenna',A0().label);const s=chosen();if(s)A.filter(a=>a.now).forEach(a=>{const v=got(a,s),p='ant_'+a.id.toLowerCase().replace(/[^a-z0-9]+/g,'_')+'_';if(v&&v.snr>1){m(p+'level',dbs(v.level),'dBFS');m(p+'over_noise',v.snr.toFixed(1),'dB')}})}
 const K=Math.round(st/1e3/E.dt);for(let i=0;(i+1)*K<=E.env.length;i++){let s=0,c=0;for(let k=i*K;k<(i+1)*K;k++)if(E.env[k]===E.env[k]){s+=E.env[k];c++}const t=(i+1)*st;if(c&&!S.phase)r(t,'metric','air_level',dbs(s/c),'dBFS','pc_adapter',0)
  if(M.pulses.length){const a=i*st/1e3,b=(i+1)*st/1e3;let on=0;for(const p of M.spans){if(p[0]>b)break;on+=Math.max(0,Math.min(b,p[1])-Math.max(a,p[0]))}r(t,'metric','air_busy',(on/(b-a)*100).toFixed(0),'%','pc_adapter',0)}}
 r(Math.ceil(T*1e3/st-1e-3)*st,'event','stop','end of recording');return o.join('\n')+'\n'}
$('tgbb').onclick=()=>save(new Blob([tgbbText()]),base()+'_for_analyzer.csv')
$('fftcsv').onclick=()=>{if(!spec)return;const n=spec.nfft,same=at&&at.length===n,q=v=>v==null?'':DB(v).toFixed(2);save(new Blob([(S.fc?'frequency':'offset_from_middle')+'_MHz,highest_dB,average_on_dB,between_pulses_dB,at_marker_dB\n'+Array.from({length:n},(_,i)=>[((S.fc+((i+.5)/n-.5)*S.fs)/1e6).toFixed(6),q(spec.mx[i]),q(spec.on?.[i]),q(spec.off?.[i]),same&&mark!=null?q(at[i]):''].join()).join('\n')+'\n']),base()+'_spectrum.csv')}
$('png').onclick=()=>{hover=null;draw();const W=1400,q=['cl','cw','cs'].map($),k=W/q[0].width,rows=M.none?['No signal stands out from the noise.']:M.groups.map((g,i)=>{const f=facts(g);return (i+1)+':  '+f.freq+'   width '+f.width+(g.steady?'   continuous':'   PRF '+f.prf+'   PRI '+f.pri+'   pulse '+f.pw)+'   '+g.mod.name+' ('+g.mod.sure+' confidence)'})
 const c=document.createElement('canvas');c.width=W;c.height=70+rows.length*26+q.reduce((s,v)=>s+v.height*k+34,0)+10;const x=c.getContext('2d');x.fillStyle='#0a1018';x.fillRect(0,0,W,c.height);x.fillStyle='#edf3fc';x.font='600 22px Segoe UI,sans-serif';x.fillText($('title').textContent,16,34);let y=66;rows.forEach((r,i)=>{x.fillStyle=COL[i];x.fillRect(16,y-12,12,12);x.fillStyle='#edf3fc';x.font='17px Segoe UI,sans-serif';x.fillText(r,38,y);y+=26});q.forEach((v,i)=>{x.fillStyle='#9daec4';x.font='15px Segoe UI,sans-serif';x.fillText(['Strength over time','Frequency over time','Spectrum: orange highest, blue average, green between pulses'][i],16,y+16);x.drawImage(v,0,y+24,W,v.height*k);y+=v.height*k+34});c.toBlob(b=>save(b,base()+'_spectrum.png'))}
return {open:safe(async f=>{stop();await open(f)}),demo:demoLoad,stop,mark:t=>setMark(t,true),hooks:h=>({onNew,onShow,onMove}=h),get has(){return !!S},get length(){return E?E.env.length*E.dt:0},redraw:()=>{if(S){draw();view()}},get test(){return {get M(){return M},get wf(){return wf},get V(){return V},get S(){return S},get mark(){return mark},get at(){return at},get A(){return A},get cur(){return cur},get sigs(){return sigs},show}}}
})()
