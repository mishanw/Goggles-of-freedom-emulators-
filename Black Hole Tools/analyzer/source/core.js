'use strict'
// Black Hole Spectrum, measuring part. Runs in the page and in node (test). Reads recordings only.
const DB=v=>10*Math.log10(Math.max(v,1e-15))
const median=a=>{if(!a.length)return NaN;let b=Float64Array.from(a).sort(),m=b.length>>1;return b.length%2?b[m]:(b[m-1]+b[m])/2}
const quant=(a,q)=>{let b=Float32Array.from(a).sort();return b[Math.min(b.length-1,Math.max(0,Math.round(q*(b.length-1))))]}
const TW={}
function fft(re,im){ // in place, power of two
 const n=re.length;let t=TW[n]
 if(!t){let c=new Float64Array(n/2),s=new Float64Array(n/2),r=new Uint32Array(n),b=Math.log2(n);for(let i=0;i<n/2;i++){c[i]=Math.cos(2*Math.PI*i/n);s[i]=-Math.sin(2*Math.PI*i/n)}for(let i=0;i<n;i++)r[i]=(r[i>>1]>>1)|((i&1)<<(b-1));t=TW[n]={c,s,r}}
 const {c,s,r}=t
 for(let i=0;i<n;i++){const j=r[i];if(j>i){let x=re[i];re[i]=re[j];re[j]=x;x=im[i];im[i]=im[j];im[j]=x}}
 for(let h=1;h<n;h*=2){const st=n/(2*h);for(let i=0;i<n;i+=2*h)for(let k=0,w=0;k<h;k++,w+=st){const a=i+k,b=a+h,xr=re[b]*c[w]-im[b]*s[w],xi=re[b]*s[w]+im[b]*c[w];re[b]=re[a]-xr;im[b]=im[a]-xi;re[a]+=xr;im[a]+=xi}}
}
const HANN={};const hann=n=>HANN[n]||(HANN[n]=Float64Array.from({length:n},(_,i)=>.5-.5*Math.cos(2*Math.PI*(i+.5)/n)))

// ---------- files. A source is {fs,fc,n,read(start,count)->{re,im,bad}}; full scale is 1; bad[i]=1 where the recorder lost samples
const TYPES={cs16:[4,'int16 I, Q'],cs8:[2,'int8 I, Q'],cu8:[2,'uint8 I, Q'],cf32:[8,'float32 I, Q']}
async function openRaw(blob,type,fs,fc,skip=0,count=null){
 const B=TYPES[type][0],n=count??Math.floor((blob.size-skip)/B)
 return {fs,fc,n,type,async read(a,m){
  a=Math.max(0,Math.floor(a));m=Math.max(0,Math.min(m,n-a));const buf=await blob.slice(skip+a*B,skip+(a+m)*B).arrayBuffer(),re=new Float32Array(m),im=new Float32Array(m)
  const d=type=='cs16'?new Int16Array(buf):type=='cs8'?new Int8Array(buf):type=='cu8'?new Uint8Array(buf):new Float32Array(buf),k=type=='cs16'?1/32768:type=='cf32'?1:1/128,o=type=='cu8'?-127.5:0
  for(let i=0;i<m;i++){re[i]=(d[2*i]+o)*k;im[i]=(d[2*i+1]+o)*k}
  return {re,im}}}
}
async function openNpy(blob,fs,fc){
 const h=new DataView(await blob.slice(0,12).arrayBuffer()),v=h.getUint8(6),len=v==1?h.getUint16(8,true):h.getUint32(8,true),at=v==1?10:12
 const t=await blob.slice(at,at+len).text(),descr=/'descr':\s*'([^']+)'/.exec(t)?.[1],shape=/\(([^)]*)\)/.exec(t)[1].split(',').filter(s=>s.trim()).map(Number)
 if(descr!=='<c8'||/'fortran_order':\s*True/.test(t))throw Error('This .npy is not complex64 in normal order.')
 const n=shape.at(-1),k=shape.slice(0,-1).reduce((a,b)=>a*b,1),ants=[];if(k>16)throw Error('This .npy holds '+k+' rows; at most 16 antennas can be read.')
 for(let i=0;i<k;i++){const s=await openRaw(blob,'cf32',fs,fc,at+len+i*n*8,n);s.type='npy, complex64';ants.push(s)}
 if(!k)throw Error('This .npy is empty.');if(k>1)ants[0].ants=ants;return ants[0]
}
const IQP={12:[30.72e6,2],8:[27e6,2],1:[15.36e6,1],4:[15.36e6,8]} // 4: four antennas at once, [I0 Q0 I1 Q1 I2 Q2 I3 Q3] a sample
async function openIqp(blobs,fc,progress=()=>{}){ // OpenOFDM's recorder (one antenna), the Analog mod's recordings, four antennas at once; parts in order
 let F=[],n=0,fmt=null,miss=0,last=-1
 for(const [p,b] of blobs.entries()){
  const C=32<<20;let base=0,dv=new DataView(await b.slice(0,C).arrayBuffer()),o=0
  while(o+16<=b.size){
   if(o+16>base+dv.byteLength||o<base){base=o;dv=new DataView(await b.slice(o,o+C).arrayBuffer());progress(o/b.size)}
   const q=o-base;if(dv.getUint32(q,true)!==0x31505149)throw Error('Broken frame at byte '+o+' of part '+(p+1)+'.')
   const f=dv.getUint8(q+6)&15,sh=dv.getUint8(q+7),m=dv.getUint16(q+8,true),lost=dv.getUint32(q+12,true),seq=dv.getUint16(q+4,true)
   if(!IQP[f])throw Error('This .iqp uses format '+f+', which this page cannot read yet (it reads 8+8 bit, four-antenna and phase recordings).')
   if(fmt!==null&&f!==fmt)throw Error('The recording changes format on the way.');fmt=f
   if(o+16+m*IQP[f][1]>b.size)break // cut off
   if(last>=0&&seq!==((last+1)&65535))miss++;last=seq;n+=lost;F.push([p,o+16,n,m,sh]);n+=m;o+=16+m*IQP[f][1]
  }}
 if(!F.length)throw Error('No whole frame in this .iqp.')
 const [fs,B]=IQP[fmt]
 const one=ant=>({fs,fc,n,type:fmt==1?'iqp, phase only':'iqp, 8+8 bit',phase:fmt==1,frames:F.length,miss,read:(a,m)=>read(a,m,ant*2,fmt==4)}),ants=(fmt==4?[0,1,2,3]:[0]).map(one)
 if(fmt==4)ants[0].ants=ants;return ants[0]
 async function read(a,m,at,four){
  a=Math.max(0,Math.floor(a));m=Math.max(0,Math.min(m,n-a));const re=new Float32Array(m),im=new Float32Array(m),bad=new Uint8Array(m).fill(1)
  let lo=0,hi=F.length-1;while(lo<hi){const c=(lo+hi+1)>>1;F[c][2]<=a?lo=c:hi=c-1}
  let e=lo;while(e+1<F.length&&F[e+1][2]<a+m&&F[e+1][0]===F[lo][0])e++
  for(let k=lo;k<F.length&&F[k][2]<a+m;){ // one read per part
   e=k;while(e+1<F.length&&F[e+1][2]<a+m&&F[e+1][0]===F[k][0])e++
   const o0=F[k][1],u=new Uint8Array(await blobs[F[k][0]].slice(o0,F[e][1]+F[e][3]*B).arrayBuffer())
   for(;k<=e;k++){const [,o,s,c,sh]=F[k],i0=Math.max(a,s),i1=Math.min(a+m,s+c),mul=four?1/128:(1<<sh)/2048,add=!four&&sh?.5:0
    for(let i=i0;i<i1;i++){const q=o-o0+(i-s)*B+at,j=i-a;bad[j]=0
     if(B==1){const w=(u[q]+.5)*Math.PI/128;re[j]=Math.cos(w)*.5;im[j]=Math.sin(w)*.5}
     else{re[j]=((u[q]<<24>>24)+add)*mul;im[j]=((u[q+1]<<24>>24)+add)*mul}}}
  }
  return {re,im,bad}}
}
function sidecar(j){ // the .json next to a recording, whichever program wrote it
 const fs=+(j.sample_rate??j.rate_hz??j.sample_rate_hz??0),fc=+(j.centre_hz??j.center_frequency_hz??j.center_hz??(j.freq_mhz?j.freq_mhz*1e6:0))
 const names=Array.isArray(j.antennas)?j.antennas.map(String):null
 return {fs,fc,names,note:j.freq_mhz&&j.nco_500k===false?'This recording may sit up to 0.5 MHz off, see center_note in its .json.':''}
}

// ---------- strength over time
async function envelope(src,progress=()=>{}){
 const b=Math.max(8,Math.round(src.fs*.5e-6),Math.ceil(src.n/12e6)),N=Math.floor(src.n/b),env=new Float32Array(N);let sr=0,si=0,sn=0,clip=0,peak=0
 const C=b*Math.max(1,Math.floor((1<<21)/b))
 for(let i=0;i<N*b;i+=C){
  const {re,im,bad}=await src.read(i,Math.min(C,N*b-i));let mr=0,mi=0;for(let k=0;k<re.length;k++){mr+=re[k];mi+=im[k]}sr+=mr;si+=mi;sn+=re.length;mr/=re.length;mi/=re.length
  if(src.phase)mr=mi=0
  for(let k=0;k<re.length;k+=b){let p=0,x=0;for(let j=k;j<k+b;j++){const r=re[j]-mr,q=im[j]-mi;p+=r*r+q*q;if(bad&&bad[j])x++;const a=Math.max(Math.abs(re[j]),Math.abs(im[j]));if(a>=.98)clip++;if(a>peak)peak=a}env[(i+k)/b]=x?NaN:p/b}
  progress(i/(N*b))
 }
 return {env,b,dt:b/src.fs,clip:src.type=='cs16'||/8/.test(src.type)?clip/sn:0,peak,dc:DB((sr/sn)**2+(si/sn)**2)}
}
// Pulses: strength stays above the noise by 6 dB. join and least in seconds
function pulses(E,{join=1e-5,least=2e-6,from=0,to=E.env.length}={}){
 const w=Math.max(1,Math.round(2e-6/E.dt)),n=to-from,s=new Float32Array(n);let a=0,c=0
 for(let i=0;i<n+w;i++){if(i<n){const v=E.env[from+i];if(v===v){a+=v;c++}}if(i>=w){const v=E.env[from+i-w];if(v===v){a-=v;c--}}const k=i-(w>>1);if(k>=0&&k<n&&i>=(w>>1))s[k]=c?Math.max(0,a/c):NaN}
 const st=Math.max(1,Math.floor(n/4e5)),smp=[];for(let i=0;i<n;i+=st)if(s[i]===s[i])smp.push(s[i])
 if(smp.length<8)return {steady:true,list:[],floor:NaN,top:NaN,thr:Infinity}
 const lo=Math.max(quant(smp,.01),1e-13),top=quant(smp,.995),geo=Math.sqrt(lo*top),off=smp.filter(v=>v<geo),floor=Math.max(median(off.length?off:smp),1e-13)
 if(!(top>6*floor))return {steady:true,list:[],floor:null,top:median(smp),thr:Infinity}
 const thr=Math.max(floor*4,top*3e-4),L=[];let on=-1,end=0,J=join/E.dt
 for(let i=0;i<=n;i++){const h=i<n&&s[i]>thr;if(h){if(on<0)on=i;else if(i-end>J&&end>on){L.push([on,end]);on=i}end=i+1}else if(on>=0&&(i===n||i-end>J)){L.push([on,end]);on=-1}}
 const list=[]
 for(const [x,y] of L){
  if((y-x)*E.dt<least)continue
  const lv=median(s.subarray(x,y).filter(v=>v===v)),half=Math.max(lv/2,thr/2),e=E.env;let p=Math.max(0,x-w),q=Math.min(n,y+w)
  while(p<q&&!(e[from+p]>half))p++;while(q>p&&!(e[from+q-1]>half))q--      // width at half power, the usual rule
  if((q-p)*E.dt<least)continue
  let gap=false;for(let i=Math.max(0,p-1);i<Math.min(n,q+1);i++)if(!(e[from+i]===e[from+i])){gap=true;break}
  list.push({t0:(from+p)*E.dt,t1:(from+q)*E.dt,pw:(q-p)*E.dt,level:lv,cut:p<=w||q>=n-w||gap})
 }
 return {steady:!list.length,list,floor,top,thr}
}
// Pulses of the same length and strength belong together; what repeats gives PRI and PRF
function trains(list){
 const G=[]
 for(const p of list){if(p.cut)continue;let g=G.find(g=>Math.abs(p.pw-g.pw)<Math.max(.12*g.pw,2e-6)&&Math.abs(DB(p.level)-DB(g.level))<5);if(!g)G.push(g={pw:p.pw,level:p.level,p:[]});g.p.push(p);g.pw=median(g.p.map(x=>x.pw));g.level=median(g.p.map(x=>x.level))}
 for(const g of G){
  // pulses cut by the file's edge still show where they start or end; only starts of whole ones are used here
  const d=g.p.slice(1).map((p,i)=>p.t0-g.p[i].t0);g.n=g.p.length;if(!d.length){g.type='seen once';continue}
  const m=median(d),near=d.map(v=>v/Math.max(1,Math.round(v/m)));g.pri=median(near);g.spread=median(near.map(v=>Math.abs(v-g.pri)))/g.pri;g.missed=d.reduce((s,v)=>s+Math.max(1,Math.round(v/m))-1,0)
  if(d.length<2){g.type='two pulses only';continue}
  const worst=Math.max(...near.map(v=>Math.abs(v-g.pri)))/g.pri
  if(worst<.01)g.type='steady'
  else{g.type=g.spread<.01?'steady with exceptions':'varies'
   for(let k=2;k<=8&&d.length>=3*k;k++)if(d.every((v,i)=>i<k||Math.abs(v-d[i-k])<.01*v)){g.type='staggered, pattern of '+k;g.pri=d.slice(0,k).reduce((a,b)=>a+b)/k;break}}
 }
 for(const g of G){g.time=g.p.reduce((s,p)=>s+p.pw,0)}
 return G.sort((a,b)=>b.time-a.time)
}

// ---------- spectrum: power per bin, fc in the middle; density is per bin with full-scale 1
async function spectrum(src,spans,nfft=1024,most=400){
 const w=hann(nfft),W=w.reduce((s,v)=>s+v*v,0)*nfft,out=new Float64Array(nfft),total=spans.reduce((s,[a,b])=>s+Math.max(0,b-a),0),step=Math.max(nfft/2,total/most);let c=0
 for(const [a,b] of spans)for(let i=a;i+nfft<=b||(i===a&&b-a>32);i+=step){
  const x=await src.read(i,Math.min(nfft,b-i)),re=new Float64Array(nfft),im=new Float64Array(nfft);if(x.bad&&x.bad.includes(1))continue
  for(let k=0;k<x.re.length;k++){re[k]=x.re[k]*w[k];im[k]=x.im[k]*w[k]}
  fft(re,im);for(let k=0;k<nfft;k++)out[(k+nfft/2)%nfft]+=(re[k]*re[k]+im[k]*im[k])/W
  c++;if(c>=most*1.5)break}
 if(c)for(let k=0;k<nfft;k++)out[k]/=c;return c?out:null
}
function band(on,off,fs){ // where the signal's spectrum stands: edges 10 dB under its body
 const n=on.length,d=new Float64Array(n),s=new Float64Array(n),base=off?null:quant(on,.05)
 for(let i=0;i<n;i++)d[i]=Math.max(0,on[i]-(off?off[i]:base*1.5))
 const z=n/2;for(let k=-2;k<=2;k++)d[z+k]=Math.min(d[z+k],Math.max(d[z-4],d[z+4]))        // the receiver's own offset sits in the middle
 for(let i=0;i<n;i++){let a=0,c=0;for(let k=-2;k<=2;k++)if(i+k>=0&&i+k<n){a+=d[i+k];c++}s[i]=a/c}
 const o=[...s].sort((a,b)=>b-a),sum=o.reduce((a,b)=>a+b,0);if(!(sum>0))return null;let acc=0,body=o[0];for(const v of o){acc+=v;if(acc>=sum/2){body=v;break}}
 const thr=body/10,gap=Math.max(3,Math.round(n*.03));let best=[0,0,0],a=-1,e=0,p=0
 for(let i=0;i<=n+gap;i++){if(i<n&&s[i]>thr){if(a<0){a=i;p=0}e=i;p+=s[i]}else if(a>=0&&i-e>gap){if(p>best[2])best=[a,e,p];a=-1}}
 // one narrow peak: use the raw bins, the 5-bin average only widens it
 let [x,y]=best;if(y-x<8){let m=x;for(let i=x;i<=y;i++)if(d[i]>d[m])m=i;x=y=m;while(x>0&&d[x-1]>d[m]/10)x--;while(y<n-1&&d[y+1]>d[m]/10)y++}
 let q0=0,q1=n-1;const tt=s.reduce((a,b)=>a+b,0);for(let i=0,c=0;i<n;i++){c+=s[i];if(c<tt*.005)q0=i+1;if(c<tt*.995)q1=i+1}q1=Math.min(q1,n-1)
 return {edge:x<=2||y>=n-3,lo99:(q0-.5-z)*fs/n,hi99:(q1+.5-z)*fs/n,lo:(x-.5-z)*fs/n,hi:(y+.5-z)*fs/n,centre:((x+y)/2-z)*fs/n,width:(y-x+1)*fs/n,share:best[2]/s.reduce((a,b)=>a+b,0),full:x<=2&&y>=n-3}
}

// ---------- modulation inside a pulse. Best guess, always with how sure and why
async function modulation(src,spans,noise,bw,centre,progress=()=>{}){
 const fs=src.fs,LS=65536,segs=[];spans=spans.filter(([a,b])=>b-a>=64)
 const long=spans.length?Math.max(...spans.map(s=>s[1]-s[0])):0;if(!long)return {name:'not known',sure:'low',why:'too little signal'}
 const len=Math.min(LS,long),pool=[];for(const [a,b] of spans)for(let i=a;i+Math.min(len,(b-a))<=b&&b-a>=len/2;i+=len)pool.push([i,Math.min(len,b-i)])
 const st=Math.max(1,pool.length/28);for(let i=0;i<pool.length;i+=st)segs.push(pool[Math.floor(i)])
 const NF=2*(1<<Math.ceil(Math.log2(len))),ac=new Float64Array(NF),kurt=[],data=[],chirps=[],bump=2*Math.PI*centre/fs
 for(const [at,m] of segs){
  const x=await src.read(at,m);if(x.bad&&x.bad.includes(1))continue
  const re=new Float64Array(NF),im=new Float64Array(NF);for(let i=0;i<m;i++){const c=Math.cos(bump*i),s=Math.sin(bump*i);re[i]=x.re[i]*c+x.im[i]*s;im[i]=x.im[i]*c-x.re[i]*s}   // signal to 0 Hz
  const xr=re.slice(0,m),xi=im.slice(0,m);data.push([xr,xi])
  // evenness of strength, in slices so that slow fading does not count; low-passed to the signal's width against noise
  const box=Math.max(1,Math.floor(fs/(2.5*Math.max(bw,1))));let y=[xr,xi];if(box>1)y=[boxed(xr,box),boxed(xi,box)]
  const nn=noise/box,sl=Math.max(256,Math.ceil(m/16));for(let i=0;i+sl<=m||i===0;i+=sl){let a=0,b=0,c=0;for(let k=i+box;k<Math.min(m,i+sl)-box;k++){const p=y[0][k]**2+y[1][k]**2;a+=p;b+=p*p;c++}a/=c;b/=c;const s=a-nn;if(c>30&&s>0)kurt.push((b-4*s*nn-2*nn*nn)/(s*s))}
  chirps.push([y,m,box])
  fft(re,im);for(let i=0;i<NF;i++){const p=re[i]*re[i]+im[i]*im[i];ac[i]+=p}
  progress(data.length/segs.length)
 }
 if(!data.length)return {name:'not known',sure:'low',why:'too little signal'}
 const k=median(kurt),res={even:k}
 // --- even strength: carrier, chirp, FM
 if(k<1.2){
  const fit=chirps.map(([y,m,box])=>line(y,m,box,fs)).filter(Boolean),lin=fit.filter(f=>f.r2>.97)
  const resol=fs/Math.min(len,1024);if(bw<=4.5*resol)return {...res,name:'plain carrier (CW)',sure:'medium',why:'one narrow line of even strength; slow modulation inside it would not show'}
  if(lin.length>fit.length*.7&&lin.length&&long<=LS*1.01){const sw=median(lin.map(f=>f.span)),up=lin.filter(f=>f.slope>0).length/lin.length
   if(Math.abs(sw)>.4*bw)return {...res,name:'chirp, '+(up>.8?'upward':up<.2?'downward':'up and down'),sure:lin.length>2?'high':'medium',sweep:Math.abs(sw),why:'the frequency moves in a straight line across '+(Math.abs(sw)/1e6).toFixed(2)+' MHz in each pulse'}}
  const tv=lines(chirps,fs);if(tv)return {...res,...tv}
  return {...res,name:'FM type (FM, FSK or similar)',sure:'medium',why:'even strength while the frequency moves'}
 }
 // --- OFDM: the end of every symbol is repeated at its start
 const im0=new Float64Array(NF);fft(ac,im0);const r0=ac[0],mag=new Float64Array(NF/2),L1=Math.floor(len/2);for(let i=0;i<=L1;i++)mag[i]=Math.hypot(ac[i],im0[i])/r0*len/(len-i)
 // under the noise only the signal's part can match itself
 let tot=0,cnt=0;for(const [a,b] of data){for(let i=0;i<a.length;i+=7){tot+=a[i]*a[i]+b[i]*b[i];cnt++}}const part=Math.max(.05,1-noise/(tot/cnt))
 const L0=Math.max(40,Math.ceil(40*fs/Math.max(bw,1))),cand=[]
 for(let i=L0;i<L1-2;i++)if(mag[i]>mag[i-1]&&mag[i]>=mag[i+1]&&mag[i]>.012){const a=Math.max(L0,Math.floor(i*.9)),b=Math.min(L1,Math.ceil(i*1.1)+8);let s=0,c=0;for(let q=a;q<b;q++)if(Math.abs(q-i)>Math.max(4,3*fs/bw)){s+=mag[q]*mag[q];c++}const z=c>8?mag[i]/Math.sqrt(s/c):0;if(z>5)cand.push({L:i,z,m:mag[i]})}
 cand.sort((a,b)=>b.m-a.m);let best=null
 for(const c of cand.slice(0,6)){const s=symbol(data,c.L,fs,bw);if(s&&(!best||s.z*c.z>best.z*best.c.z))best={...s,c}}
 if(best){
  const L=best.c.L,e=[mag[L-1],mag[L],mag[L+1]],dx=(e[0]-e[2])/(2*(e[0]-2*e[1]+e[2]))||0,Tu=(L+Math.max(-.5,Math.min(.5,dx)))/fs
  return {...res,name:'OFDM',sure:long<6*best.Ts?'low':best.z>8&&best.c.z>8?'high':'medium',tu:Tu,ts:best.Ts/fs,spacing:1/Tu,carriers:Math.round(bw*Tu),why:'every '+(best.Ts/fs*1e6).toFixed(1)+' µs the signal repeats a piece from '+(Tu*1e6).toFixed(1)+' µs earlier'}
 }
 if(k>1.65)return {...res,name:'noise-like digital',sure:'low',why:'uneven like OFDM or a wide digital signal, but no repeating symbol was found',peaks:cand.slice(0,3)}
 return {...res,name:'digital, one carrier (PSK or QAM type)',sure:'low',why:'strength changes a little, less than OFDM does'}
}
function boxed(x,b){const y=new Float64Array(x.length);let s=0;for(let i=0;i<x.length;i++){s+=x[i];if(i>=b)s-=x[i-b];y[i]=s/b}return y}
function line(y,m,box,fs){ // straight-line fit of the frequency over the piece, skipping its edges
 const P=48,a=Math.floor(m*.04)+box,b=m-Math.floor(m*.04),h=Math.floor((b-a)/P);if(h<4)return null
 const f=[];for(let p=0;p<P;p++){let r=0,q=0;for(let i=a+p*h;i<a+(p+1)*h;i++){r+=y[0][i]*y[0][i-1]+y[1][i]*y[1][i-1];q+=y[1][i]*y[0][i-1]-y[0][i]*y[1][i-1]}f.push(Math.atan2(q,r)*fs/2/Math.PI)}
 const mx=(P-1)/2,my=f.reduce((s,v)=>s+v,0)/P;let sxy=0,sxx=0,syy=0;f.forEach((v,i)=>{sxy+=(i-mx)*(v-my);sxx+=(i-mx)**2;syy+=(v-my)**2})
 const sl=sxy/sxx;return {slope:sl,span:sl*m/h,r2:syy?sxy*sxy/sxx/syy:0}
}
function lines(segs,fs){ // analog video: the picture's lines repeat, NTSC every 63.556 us, PAL every 64
 const D=Math.max(1,Math.round(fs/4e6)),R=fs/D,T=[63.5556e-6,64e-6],K=8,sum=[0,0,0];let c=0
 for(const [y,m,box] of segs){const N=Math.floor((m-box-1)/D);if(N/R<12*64e-6)continue
  const f=new Float64Array(N);let mean=0;for(let i=0;i<N;i++){let r=0,q=0;for(let j=0;j<D;j++){const a=box+1+i*D+j;r+=y[0][a]*y[0][a-1]+y[1][a]*y[1][a-1];q+=y[1][a]*y[0][a-1]-y[0][a]*y[1][a-1]}f[i]=Math.atan2(q,r);mean+=f[i]}mean/=N;let v=0;for(let i=0;i<N;i++){f[i]-=mean;v+=f[i]*f[i]}v/=N
  const at=l=>{const n=Math.floor(l),w=l-n;let s=0;for(let i=0;i+n+1<N;i++)s+=f[i]*(f[i+n]*(1-w)+f[i+n+1]*w);return s/(N-n-1)/v}
  T.forEach((t,j)=>{for(let k=1;k<=K;k++)sum[j]+=at(k*t*R)/K});for(let k=1;k<=K;k++)sum[2]+=at((k-.4)*T[0]*R)/K;c++}
 if(!c)return null;const [n,p,o]=sum.map(v=>v/c),m=Math.max(n,p);if(m<.2||m-o<.12)return null
 const d=Math.abs(n-p);return {analog:true,name:'Analog'+(d<.02?'':n>p?' (NTSC)':' (PAL)'),sure:m>.4?'high':'medium',why:'even strength, and the picture lines repeat every '+(d<.02?'63.6 or 64':n>p?'63.56':'64.00')+' µs',line:n>p?T[0]:T[1]}
}
function symbol(data,L,fs,bw){ // how often the repeated piece comes back
 const w=Math.max(2,Math.round(L/64)),hi=Math.floor(L*1.4)+2,sum=new Float64Array(hi+1);let used=0
 for(const [a,b] of data){const n=a.length-L;if(n<hi*1.5)continue;const M=2*(1<<Math.ceil(Math.log2(n))),re=new Float64Array(M),im=new Float64Array(M);let mr=0,mi=0
  for(let i=0;i<n;i++){re[i]=a[i]*a[i+L]+b[i]*b[i+L];im[i]=b[i]*a[i+L]-a[i]*b[i+L];mr+=re[i];mi+=im[i]}mr/=n;mi/=n;for(let i=0;i<n;i++){re[i]-=mr;im[i]-=mi}
  fft(re,im);for(let i=0;i<M;i++){const q=Math.min(i,M-i)/M,p=q?Math.sin(Math.PI*q*w)/(w*Math.sin(Math.PI*q)):1;re[i]=(re[i]*re[i]+im[i]*im[i])*p*p;im[i]=0}
  fft(re,im);for(let i=0;i<=hi;i++)sum[i]+=re[i]/(n-i);used++}
 if(!used)return null
 // the pieces also match themselves near zero; look only where a symbol can end
 const lo=Math.floor(L*1.015)+w;let m=0,at=0;const v=[];for(let i=lo;i<hi;i++){v.push(sum[i]);if(sum[i]>m){m=sum[i];at=i}}
 const rho=(m-quant(v,.1))/sum[0]                                    // share of the repeated piece's pattern that comes back one symbol later
 return rho>.12&&at>lo+1&&at<hi-2?{Ts:at,z:rho*40,rho}:null
}

// ---------- everything together, over a stretch of the recording in seconds
async function measureOne(src,E,opt={},say=()=>{}){
 const from=Math.max(0,Math.round((opt.t0??0)/E.dt)),to=Math.min(E.env.length,Math.round((opt.t1??E.env.length*E.dt)/E.dt)),P=pulses(E,{...opt,from,to}),fs=src.fs,out={steady:P.steady,floor:P.floor,top:P.top,thr:P.thr,pulses:P.list,t0:from*E.dt,t1:to*E.dt}
 if(src.phase)out.phase=true
 if(P.steady){
  const on=await spectrum(src,[[Math.round(from*E.b),to*E.b]]);if(!on)return {...out,none:true}
  const given=opt.noise?opt.noise*fs/on.length:0,lo=given||quant(on,.05),hi=quant(on,.98),B=band(on,given?new Float64Array(on.length).fill(given*1.5):null,fs);out.contrast=DB(hi/lo);let mx=Math.max(...on);if(!B||DB(mx/lo)<6||(DB(hi/lo)<3&&DB(mx/quant(on,.5))<8))return {...out,none:true}
  out.level=out.top;say('modulation');const spans=[];const a=from*E.b,b=to*E.b,S=65536;for(let k=0;k<28;k++){const i=Math.floor(a+(b-a-S)*k/27);if(i>=a&&i+S<=b&&(!spans.length||i>=spans.at(-1)[1]))spans.push([i,i+S])}if(!spans.length)spans.push([a,b])
  // noise in the whole band, from the emptiest twentieth of the spectrum
  const nz=src.phase?0:Math.min(lo*on.length,out.top*.98),mod=await modulation(src,spans,nz,B.width,B.centre)
  if(mod.analog||/^FM/.test(mod.name)){B.lo=B.lo99;B.hi=B.hi99;B.width=B.hi-B.lo;B.centre=(B.hi+B.lo)/2;B.w99=true}   // FM has a tall middle and wide wings
  return {...out,groups:[{steady:true,band:B,mod,level:out.top,n:0}],snr:src.phase?null:DB((out.top-nz)/nz)}
 }
 const off=[];let e=from*E.dt;for(const p of [...P.list,{t0:to*E.dt,t1:0}]){const a=Math.ceil((e+4e-6)*fs),b=Math.floor((p.t0-4e-6)*fs);if(b-a>64)off.push([a,b]);e=p.t1}
 const quiet=await spectrum(src,off,1024,200),G=trains(P.list)
 // nothing whole: measure what there is of the cut pulses
 if(!G.length&&P.list.length)G.push({pw:null,p:P.list,level:median(P.list.map(p=>p.level)),n:P.list.length,type:'only cut-off pulses',time:0})
 out.more=Math.max(0,G.length-6);out.groups=G.slice(0,6)
 for(const [i,g] of out.groups.entries()){
  say('signal '+(i+1)+' of '+out.groups.length);const sp=g.p.map(p=>[Math.ceil(p.t0*fs)+2,Math.floor(p.t1*fs)-2]).filter(([a,b])=>b-a>64)
  const nf=sp.length&&median(sp.map(s=>s[1]-s[0]))<1500?256:1024,on=await spectrum(src,sp,nf,300),q=quiet&&(nf===1024?quiet:Float64Array.from({length:nf},(_,i)=>{let s=0;for(let k=0;k<4;k++)s+=quiet[i*4+k];return s}))
  g.band=on&&band(on,q,fs);g.snr=DB(Math.max(g.level-P.floor,1e-15)/P.floor);g.duty=g.pri?g.pw/g.pri:null
  g.mod=g.band?await modulation(src,sp,P.floor,g.band.width,g.band.centre):{name:'not known',sure:'low',why:'too little signal'}
 }
 for(const p of P.list){p.g=out.groups.findIndex(g=>g.p.includes(p))}
 out.duty=P.list.reduce((s,p)=>s+p.pw,0)/((to-from)*E.dt);return out
}

// ---------- signals on the air at the same moment: find the occupied pieces of the band, cut each out, measure each alone
async function regions(src,a,b){ // a..b in samples. Pieces of the band with empty space between them
 const n=1024,w=hann(n),W=w.reduce((s,v)=>s+v*v,0)*n,RAW=[],T=Math.min(3000,Math.floor((b-a)/n)),st=(b-a-n)/Math.max(1,T-1),P=[],bw=src.fs/n;if(T<8||src.phase)return null
 for(let t=0;t<T;t++){const x=await src.read(a+t*st,n);if(x.bad&&x.bad.includes(1))continue;const re=new Float64Array(n),im=new Float64Array(n);for(let i=0;i<n;i++){re[i]=x.re[i]*w[i];im[i]=x.im[i]*w[i]}fft(re,im)
  const p=new Float32Array(n);for(let i=0;i<n;i++)p[(i+n/2)%n]=(re[i]*re[i]+im[i]*im[i])/W;const z=n/2,c=(p[z-4]+p[z+4])/2;for(let k=-3;k<=3;k++)p[z+k]=Math.min(p[z+k],c)
  const s=new Float32Array(n);let u=0;for(let i=-4;i<n+4;i++){if(i+4<n)u+=p[i+4];if(i-5>=0)u-=p[i-5];if(i>=0&&i<n)s[i]=Math.max(u,0)/(Math.min(n-1,i+4)-Math.max(0,i-4)+1)}P.push(s);RAW.push(p)}
 if(P.length<8)return null
 const low=new Float32Array(n),col=new Float32Array(P.length);for(let j=0;j<n;j++){for(let t=0;t<P.length;t++)col[t]=P[t][j];low[j]=quant(col,.1)}
 const base=Math.max(quant(low,.08),1e-16),fl=low.map(v=>Math.max(base,Math.min(v,base*5))),act=new Float64Array(n),pw=new Float64Array(n),hit=P.map(s=>{let m=0;for(const v of s)if(v>m)m=v;const h=new Uint8Array(n);for(let j=0;j<n;j++)if(s[j]>Math.max(fl[j]*5,m*1e-3)){h[j]=1;act[j]++;pw[j]+=s[j]}return h})
 const need=Math.max(3,P.length*.004),gap=Math.max(3,Math.round(6e5/bw));let R=[],on=-1,e=0;for(let j=0;j<=n;j++){if(j<n&&act[j]>=need){if(on<0||j-e>gap){if(on>=0)R.push([on,e]);on=j}e=j}}if(on>=0)R.push([on,e])
 R=R.map(([x,y])=>{let s=0,m=0;for(let j=x;j<=y;j++){s+=pw[j];m=Math.max(m,pw[j]/act[j])}return {x,y,pw:s,top:m,t:hit.map(h=>{let c=0;for(let j=x;j<=y;j++)c+=h[j];return c>=Math.max(1,(y-x+1)*.15)?1:0})}}).filter(r=>r.y-r.x>=2&&r.t.some(v=>v))
 const same=(p,q)=>{let u=0,i=0;p.t.forEach((v,k)=>{if(v||q.t[k])u++;if(v&&q.t[k])i++});return u?i/u:0},inside=(p,q)=>{let c=0,i=0;p.t.forEach((v,k)=>{if(v){c++;if(q.t[k])i++}});return i/c}
 const mirror=r=>{let s=0,c=0;r.t.forEach((v,t)=>{if(!v)return;const p=RAW[t];let a=0,b=0,aa=0,bb=0,ab=0,m=0;for(let j=Math.max(1,r.x);j<=r.y;j++){const u=Math.log(p[j]+1e-20),w=Math.log(p[n-j]+1e-20);a+=u;b+=w;aa+=u*u;bb+=w*w;ab+=u*w;m++}const d=Math.sqrt((aa-a*a/m)*(bb-b*b/m));if(d>0){s+=(ab-a*b/m)/d;c++}});return c?s/c:0}   // same fine pattern, flipped
 // the receiver's own mirror image of a strong signal
 R=R.filter(r=>!R.some(q=>q!==r&&q.top>r.top*100&&Math.min(n-r.x,q.y)-Math.max(n-r.y,q.x)>.6*(r.y-r.x)&&mirror(r)>.3))
 // a signal beyond the edge folds back in at the other edge
 R=R.filter(r=>!R.some(q=>q!==r&&q.pw>r.pw&&(r.x<=2&&q.y>=n-3||r.y>=n-3&&q.x<=2)&&inside(r,q)>.6))
 // one signal with a hole in it (fading, or an FM signal's side bands): close together, always on and off together
 for(let i=0;i+1<R.length;){const p=R[i],q=R[i+1];if((q.x-p.y)*bw<3e6&&same(p,q)>.85){p.y=q.y;p.pw+=q.pw;p.top=Math.max(p.top,q.top);p.t=p.t.map((v,k)=>v|q.t[k]);R.splice(i+1,1)}else i++}
 const all=R.reduce((s,r)=>s+r.pw,0);R=R.filter(r=>r.pw>all*1e-4)
 // at the same moment? Signals that only take turns are told apart by time already
 let both=false;for(let i=0;i<R.length;i++)for(let j=0;j<i;j++)if(R[i].t.some((v,k)=>v&&R[j].t[k]))both=true
 return {R:R.map(r=>({lo:(r.x-n/2)*bw,hi:(r.y+1-n/2)*bw,pw:r.pw})),both,noise:base/bw/.8}   // noise per Hz; the lowest places read a little low
}
function cutout(src,lo,hi,room){ // one piece of the band as a source of its own, at a lower rate. room: free space beside it, Hz
 const NF=8192,fs=src.fs,bin=fs/NF,edge=Math.max(4*bin,Math.min(room*.45,1e6)),wide=hi-lo+2*edge;let M=NF;while(M>256&&M/2*bin>=wide*1.1)M/=2
 const mid=Math.round((lo+hi)/2/bin),O=NF/8,k=NF/M,hop=NF-2*O,out={fs:fs*M/NF,fc:src.fc+mid*bin,n:Math.floor(src.n/k),type:src.type+', cut out',shift:mid*bin}
 const g=new Float64Array(M);for(let i=0;i<M;i++){const f=((i<M/2?i:i-M)+mid)*bin,d=Math.max(lo-f,f-hi);g[i]=d<=0?1:d>=edge?0:.5+.5*Math.cos(Math.PI*d/edge)}
 let cache=new Map
 async function block(q){if(cache.has(q))return cache.get(q)
  const s=q*hop-O,x=await src.read(Math.max(0,s),NF-Math.max(0,-s)),re=new Float64Array(NF),im=new Float64Array(NF),at=Math.max(0,-s);re.set(x.re,at);im.set(x.im,at);fft(re,im)
  const r=new Float64Array(M),i2=new Float64Array(M);for(let i=0;i<M;i++){const j=(((i<M/2?i:i-M)+mid)%NF+NF)%NF;r[i]=re[j]*g[i];i2[i]=-im[j]*g[i]}fft(r,i2)
  const a=O/k,m=hop/k,R=new Float32Array(m),I=new Float32Array(m),bad=x.bad&&x.bad.includes(1)?new Uint8Array(m):null,ph=-2*Math.PI*((mid*((s%NF+NF)%NF))%NF)/NF,c=Math.cos(ph)/NF,d=Math.sin(ph)/NF
  for(let i=0;i<m;i++){const u=r[a+i],v=-i2[a+i];R[i]=u*c-v*d;I[i]=u*d+v*c;if(bad){const z=O+i*k-at;if(x.bad[z]||x.bad[z+k-1])bad[i]=1}}
  const o={R,I,bad};if(cache.size>40)cache.delete(cache.keys().next().value);cache.set(q,o);return o}
 out.read=async(a,m)=>{a=Math.max(0,Math.floor(a));m=Math.max(0,Math.min(m,out.n-a));const re=new Float32Array(m),im=new Float32Array(m),H=hop/k;let bad=null
  for(let q=Math.floor(a/H);q*H<a+m;q++){const b=await block(q),i0=Math.max(a,q*H),i1=Math.min(a+m,(q+1)*H);re.set(b.R.subarray(i0-q*H,i1-q*H),i0-a);im.set(b.I.subarray(i0-q*H,i1-q*H),i0-a);if(b.bad){bad??=new Uint8Array(m);bad.set(b.bad.subarray(i0-q*H,i1-q*H),i0-a)}}
  return bad?{re,im,bad}:{re,im}}
 return out
}
async function measure(src,E,opt={},say=()=>{}){
 const T=E.env.length*E.dt,t0=opt.t0??0,t1=opt.t1??T,one=()=>measureOne(src,E,opt,say).then(m=>({...m,spans:m.steady?[[t0,t1]]:m.pulses.map(p=>[p.t0,p.t1])}));say('which frequencies are in use')
 const Q=await regions(src,Math.floor(t0*src.fs),Math.min(src.n,Math.floor(t1*src.fs)));if(!Q||Q.R.length<2||!Q.both)return one()
 // several at once. Long recordings: the first 0.3 s is enough, and cutting out is slow
 const end=Math.min(t1,t0+.3),L=Q.R.slice().sort((a,b)=>b.pw-a.pw).slice(0,6).sort((a,b)=>a.lo-b.lo),groups=[],pulses_=[],out={multi:true,steady:false,thr:Infinity,t0,t1:end,cutShort:end<t1,left:Q.R.length-L.length}
 for(const [i,r] of L.entries()){const at=Q.R.indexOf(r),room=Math.min(at?r.lo-Q.R[at-1].hi:2e6,at+1<Q.R.length?Q.R[at+1].lo-r.hi:2e6),c=cutout(src,r.lo,r.hi,Math.max(0,room)),name='piece '+(i+1)+' of '+L.length
  // only the asked stretch, plus nothing else
  const from=Math.floor(t0*c.fs),sub={...c,n:Math.min(c.n-from,Math.floor((end-t0)*c.fs)),read:(a,m)=>c.read(from+Math.max(0,Math.floor(a)),Math.min(m,sub.n-Math.floor(a)))};say(name)
  const e=await envelope(sub,()=>say(name)),m=await measureOne(sub,e,{join:opt.join,least:opt.least,noise:Q.noise},s=>say(name));if(m.none)continue
  for(const p of m.pulses){p.t0+=t0;p.t1+=t0}
  for(const g of m.groups){g.piece=i;if(g.steady){g.snr=m.snr;g.whole=[t0,end]}if(g.band){for(const k of ['lo','hi','lo99','hi99','centre'])g.band[k]+=c.shift;g.band.edge=g.band.lo<=-src.fs/2+.01*src.fs||g.band.hi>=src.fs/2-.01*src.fs}g.own=m.pulses;groups.push(g)}
  for(const p of m.pulses){p.of=p.g>=0?m.groups[p.g]:null;p.piece=i;pulses_.push(p)}
 }
 if(!groups.length)return one()
 const pwr=g=>g.level*(g.steady?1:Math.min(1,(g.time||0)/(end-t0)));groups.sort((a,b)=>pwr(b)-pwr(a));out.more=Math.max(0,groups.length-6);out.groups=groups.slice(0,6);out.pieces=L.length
 for(const p of pulses_){p.g=p.of?out.groups.indexOf(p.of):-1;delete p.of}
 out.pulses=pulses_.sort((a,b)=>a.t0-b.t0);out.floor=Q.noise*src.fs;out.top=NaN
 const sp=[];if(groups.some(g=>g.steady))sp.push([t0,end]);else for(const p of out.pulses){const l=sp.at(-1);if(l&&p.t0<=l[1])l[1]=Math.max(l[1],p.t1);else sp.push([p.t0,p.t1])}out.spans=sp
 return out
}

// ---------- the same signals on several antennas that were received at the same moment. L: [{src,E,M,clip}]
const alike=(g,h)=>!!g.band&&!!h.band&&!g.steady===!h.steady&&Math.abs(g.band.centre-h.band.centre)<Math.max(1e6,.25*g.band.width)&&(g.steady||(g.pw==null?h.pw==null:h.pw!=null&&Math.abs(g.pw-h.pw)<Math.max(.15*g.pw,3e-6)))
function quiet(E,off,nf,fs){ // the emptiest moments between the pulses: weak tails and other signals must not count as noise
 const W=[];for(const [a,b] of off)for(let i=a;i+nf<=b;i+=nf){let s=0,c=0;for(let k=Math.ceil(i/E.b);k<Math.floor((i+nf)/E.b);k++){s+=E.env[k];c++}if(c&&s===s)W.push([i,s/c])}
 if(!W.length)return off;const t=quant(W.map(w=>w[1]),.1)*1.5;return W.filter(w=>w[1]<=t).map(([i])=>[i,i+nf])}
async function across(L){
 const out=[],all=[];for(const [i,a] of L.entries())if(!a.M.none&&!a.src.phase)for(const g of a.M.groups)if(g.band)all.push({i,g})
 all.sort((x,y)=>y.g.level-x.g.level)
 for(const {i,g} of all){const old=out.find(s=>alike(s.g,g));if(old){old.own[i]??=g;continue}if(out.length>=6)continue;const own=[];own[i]=g;out.push({g,from:i,own})}
 for(const s of out){ // strength on every antenna over the same stretches of time and the same band, also where the antenna alone hears too little
  const g=s.g,M=L[s.from].M,fs=L[0].src.fs,on=g.steady?[[Math.ceil((g.whole?.[0]??M.t0??0)*fs),Math.floor((g.whole?.[1]??M.t1??0)*fs)]]:g.p.map(p=>[Math.ceil(p.t0*fs)+2,Math.floor(p.t1*fs)-2]).filter(([a,b])=>b-a>64),off=[]
  if(!g.steady){let e=M.t0??0;for(const p of [...(g.own||M.pulses),{t0:M.t1,t1:0}]){const a=Math.ceil((e+4e-6)*fs),b=Math.floor((p.t0-4e-6)*fs);if(b-a>300)off.push([a,b]);e=Math.max(e,p.t1)}}
  const nf=on.length&&median(on.map(x=>x[1]-x[0]))<1500?256:1024,j0=Math.max(0,Math.round((g.band.lo/fs+.5)*nf)),j1=Math.min(nf,Math.max(j0+1,Math.round((g.band.hi/fs+.5)*nf)));s.at=[]
  for(const a of L){const x=on.length&&await spectrum(a.src,on,nf,160),q=off.length?await spectrum(a.src,quiet(a.E,off,nf,fs),nf,160):null;if(!x){s.at.push(null);continue}
   let p=0,z=0;const low=q?0:quant(x,.05);for(let j=j0;j<j1;j++){p+=x[j];z+=q?q[j]:low}s.at.push({level:Math.max(p-z,0),noise:z,snr:p>z?DB((p-z)/z):-99})}
  s.best=-1;for(const [k,v] of s.at.entries())if(v&&v.snr>1&&!(L[k].clip>.01)&&(s.best<0||v.level>s.at[s.best].level))s.best=k
 }
 const much=s=>s.g.level*(s.g.steady?L[0].src.n/L[0].src.fs:s.g.time||0);return out.filter(s=>s.best>=0||L.some(a=>a.clip>.01)).sort((a,b)=>much(b)-much(a))   // what is on the air most comes first
}

// made-up signal for trying the page: OFDM video bursts, a chirp in the gaps, a weak steady carrier
function demo(){
 const fs=20e6,n=Math.round(fs*.06),re=new Float32Array(n),im=new Float32Array(n);let s=12345;const R=()=>(s=(s*1103515245+12345)&0x7fffffff)/0x7fffffff,G=()=>Math.sqrt(-2*Math.log(R()+1e-12))*Math.cos(2*Math.PI*R())
 for(let i=0;i<n;i++){re[i]=G()*.002;im[i]=G()*.002}
 for(let t=.001;t<.058;t+=.007)for(let y=0,at=Math.round(t*fs);y<44&&at+2176<n;y++,at+=2176){const a=new Float64Array(2048),b=new Float64Array(2048);for(let k=1;k<=740;k++)for(const j of [k,2048-k]){a[j]=(R()>.5?1:-1)*.0045;b[j]=(R()>.5?1:-1)*.0045}fft(a,b);for(let i=0;i<2176;i++){const j=(i+2048-128)%2048;re[at+i]+=a[j];im[at+i]+=b[j]}}
 for(let t=.0063;t<.058;t+=.007){const at=Math.round(t*fs),m=Math.round(5e-4*fs);for(let i=0;i<m&&at+i<n;i++){const u=i/fs,f=2*Math.PI*(-2e6*u+4e6/5e-4/2*u*u);re[at+i]+=.05*Math.cos(f);im[at+i]+=.05*Math.sin(f)}}
 // four receivers: the same signal at four strengths, each with its own noise
 const ants=[.6,.35,1,.03].map((k,j)=>{const x=re.map(v=>v*k+(j?G()*.002:0)),y=im.map(v=>v*k+(j?G()*.002:0));return {fs,fc:5800e6,n,type:'made-up signal',async read(a,m){a=Math.max(0,Math.floor(a));return {re:x.slice(a,a+m),im:y.slice(a,a+m)}}}})
 ants[0].ants=ants;ants[0].names=['mid_1','mid_2','left_fold','right_head'];return ants[0]
}
if(typeof module!=='undefined')module.exports={fft,openRaw,openNpy,openIqp,sidecar,envelope,pulses,trains,regions,cutout,measureOne,spectrum,band,measure,across,demo,DB,median}
