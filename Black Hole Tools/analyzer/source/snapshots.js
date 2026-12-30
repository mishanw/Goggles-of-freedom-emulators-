// Makes pretend goggles snapshots: node snapshots.js OUTFOLDER [count]. Made-up signal, format 4 (.iqp, four antennas at once) with its .json.
// Every second snapshot has the side switches the other way round. Loudness of each antenna in dB, for checking:
const LOUD={mid_1:-4,mid_2:-9,left_fold:0,left_head:-14,right_fold:-6,right_head:-20}
const c=require('./core.js'),fs=require('fs'),path=require('path'),FS=15.36e6
async function snap(k,ms=30,start=0){
 const d=c.demo().ants[2],n=Math.round(ms*1e-3*FS),x=await d.read(start,n),names=['mid_1','mid_2',k%2?'left_head':'left_fold',k%2?'right_fold':'right_head'],F=[],N=3966;let r=k*7919+1
 const R=()=>(r=(r*1103515245+12345)&0x7fffffff)/0x7fffffff,G=()=>Math.sqrt(-2*Math.log(R()+1e-12))*Math.cos(2*Math.PI*R())*.004,q=v=>Math.max(-128,Math.min(127,Math.round(v*128))),K=names.map(a=>.8*10**(LOUD[a]/20))
 for(let i=0,seq=0;i<n;i+=N,seq++){const m=Math.min(N,n-i),b=Buffer.alloc(16+m*8);let pk=0;for(let j=0;j<m;j++)for(let a=0;a<4;a++){const u=q(x.re[i+j]*K[a]+G()),v=q(x.im[i+j]*K[a]+G());pk=Math.max(pk,Math.abs(u),Math.abs(v));b.writeInt8(u,16+j*8+a*2);b.writeInt8(v,17+j*8+a*2)}
  b.writeUInt32LE(0x31505149,0);b.writeUInt16LE(seq&65535,4);b[6]=4;b[7]=4;b.writeUInt16LE(m,8);b.writeUInt16LE(pk<<4,10);F.push(b)}
 return {iqp:Buffer.concat(F),json:JSON.stringify({sample_rate:FS,centre_hz:5732e6,antennas:names,gain_db:40,note:'made-up signal, not a real recording'})}}
module.exports={snap,LOUD}
if(require.main===module)(async()=>{const out=process.argv[2];if(!out)throw Error('Give a folder.');fs.mkdirSync(out,{recursive:true});for(let k=0;k<+(process.argv[3]||2);k++){const s=await snap(k),f=path.join(out,'snap_'+String(k).padStart(6,'0'));fs.writeFileSync(f+'.iqp',s.iqp);fs.writeFileSync(f+'.json',s.json)}})()
