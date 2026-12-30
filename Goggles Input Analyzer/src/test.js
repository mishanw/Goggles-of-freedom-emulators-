const C=require('./core.js'),fs=require('fs'),A=require('assert'),near=(a,b,e,m)=>A(Math.abs(a-b)<=e,`${m}: ${a} should be ${b}`)
// property check: random true changes, noise, rounding, a common level shift
let s=5,seed=()=>(s=s*48271%2147483647)/2147483647,wrong=0,N=0,cover=0
for(let q=0;q<800;q++){const turn=[0,1,2,3].map(()=>[0,1,2,3].map(()=>q%2?-seed()*8:0));const lev=[0,1,2,3].map(()=>-seed()*10),true_=(seed()-.5)*16,ch=Math.floor(seed()*4),mk=(add,off)=>{let o='';for(let k=1;k<=24;k++){const p=lev.map((x,i)=>10**((x+(i===ch?add:0)+turn[Math.min(3,(k-1)/6|0)][i]+(seed()+seed()+seed()-1.5)*2)/10)),t=p.reduce((a,b)=>a+b);o+=`2026-12-30 14:${String(off+(k/6|0)).padStart(2,0)}:${String(k%6*10).padStart(2,0)} t=${k*10} 5806 MHz bw=20 fields/s=59.9 synced=99% noise=0.4% weak=0 signal_db=-44 gain=12 | lost | antennas ${p.map(x=>(x*100/t).toFixed(0)).join('/')} %\n`}return o}
 const r=C.radioLog(mk(0,1)+mk(true_,20),'y'),c=C.compare(r[0],r[1],[0,1,2,3].map(i=>i===ch),['fold','fold']),x=c.rx[ch];if(x.floor)continue;N++;if(Math.abs(x.d-true_)<=x.pm)cover++;if(x.verdict!=='same'&&Math.sign(x.d)!==Math.sign(true_))wrong++}
console.log(`random swaps: ${N}, true value inside the range: ${cover}, wrong direction: ${wrong}`);A(cover/N>.95);A.equal(wrong,0)
for(const [t,m] of [['hello','no Analog'],['2026-12-30 14:00:00 t=10 5806 MHz bw=20 fields/s=1 synced=99% signal_db=-44 gain=12 | pairs','All four']])A.throws(()=>C.radioLog(t,'z'),e=>e.message.includes(m))
A.equal(C.spots([[20,25],[21,26],[22,23],[30,34],[10,15]]).verdict,'better');A.equal(C.spots([[20,25],[21,26],[22,23],[30,34],[10,9]]).verdict,'same');A.equal(C.spots([[1,2]]).verdict,'few')
const f=__dirname+'/../../Black Hole Tools/recorder/samples/rec_000001.csv',b=fs.readFileSync(f),q=C.read(b.buffer.slice(b.byteOffset,b.byteOffset+b.length),'recorder.csv')[0];A(q.rows.length>5);console.log('recorder sample:',q.rows.length,'s',q.rows[0].lev.map(x=>x.toFixed(1)))
console.log('core ok')
