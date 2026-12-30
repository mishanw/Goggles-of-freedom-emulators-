// One set of files, one clock. Moving in one part moves the others; idea and rules from ChatGPT's 0.2
const byId=id=>document.getElementById(id),movie=byId('movie');let movieURL='',seeking=false
const kinds={film:/\.(mp4|mov|m4v|webm|mkv|avi|ts)$/i,log:/\.csv$/i}
function layout(){const r=Radio.has,t=Tele.has,f=!!movieURL,n=r+t+f;byId('intro').hidden=n>0;byId('work').hidden=!n;byId('side').hidden=!(f||n>1);byId('film').hidden=!f;byId('work').classList.toggle('film',f)
 byId('linkbox').hidden=n<2;byId('lv').hidden=!f;byId('lr').hidden=!r;byId('zero').textContent=t?'Seconds after the first line of the goggles log. If the video began 2 seconds before the log, enter -2. Check with something you can see in both.':'Seconds on a shared clock that you choose. Check with something you can see in both.'}
function relayout(){const before=byId('work').className;layout();if(before!==byId('work').className){Tele.paint();Radio.redraw()}}
async function take(list){list=[...list];if(!list.length)return
 const film=list.filter(f=>kinds.film.test(f.name)||/^video\//.test(f.type)),log=list.filter(f=>kinds.log.test(f.name)),rest=list.filter(f=>!film.includes(f)&&!log.includes(f))
 if(film.length){openFilm(film[0]);if(film.length>1)byId('sync').textContent='Showing the first video only.'}
 if(log.length)await Tele.load(log)
 if(rest.length)await Radio.open(rest)
 relayout()}
function openFilm(f){if(movieURL)URL.revokeObjectURL(movieURL);unlink();byId('videoZero').value=0;byId('filmname').textContent=f.name;movie.src=movieURL=URL.createObjectURL(f);relayout()}
function unlink(){byId('linked').checked=false;byId('sync').textContent=''}
// t: seconds on the shared clock; from: the part that moved
function follow(t,from){if(!byId('linked').checked)return;const w=[]
 if(Tele.has&&from!=='log'&&!Tele.show(t))w.push('outside the log shown')
 if(movieURL&&from!=='film'){const p=t-(+byId('videoZero').value||0);if(p>=0&&p<movie.duration){movie.pause();if(Math.abs(movie.currentTime-p)>1e-4){seeking=true;movie.currentTime=p}}else w.push('outside the video')}
 if(Radio.has&&from!=='radio'){const p=t-(+byId('iqZero').value||0);if(p>=0&&p<=Radio.length)Radio.mark(p);else w.push('outside the radio recording')}
 byId('sync').textContent=w.length?'This moment is '+w.join(' and ')+'. That part stays where it was.':''}
Tele.hooks({onNew:unlink,onShow:relayout,onMove:t=>follow(t,'log')})
Radio.hooks({onNew:unlink,onShow:relayout,onMove:t=>follow(t+(+byId('iqZero').value||0),'radio')})
const filmClock=()=>movie.currentTime+(+byId('videoZero').value||0)
movie.ontimeupdate=()=>{if(!movie.paused)follow(filmClock(),'film')}
movie.onseeked=()=>{if(seeking){seeking=false;return}if(movie.paused)follow(filmClock(),'film')}
movie.onerror=()=>{if(movieURL)byId('filmname').textContent='This browser cannot play that video. Try an H.264 .mp4.'}
byId('filmoff').onclick=()=>{movie.pause();unlink();URL.revokeObjectURL(movieURL);movieURL='';movie.removeAttribute('src');movie.load();relayout()}
byId('linked').onchange=()=>{byId('sync').textContent='';if(movieURL)follow(filmClock(),'film')}
byId('open').onclick=byId('open2').onclick=()=>byId('pick').click();byId('pick').onchange=e=>{const f=[...e.target.files];e.target.value='';take(f)}
addEventListener('dragover',e=>e.preventDefault());addEventListener('drop',e=>{e.preventDefault();take(e.dataTransfer.files)})
byId('demo').onclick=async()=>{Tele.demo();await Radio.demo();byId('iqZero').value=100;byId('linked').checked=true;relayout();Radio.mark(.0107);follow(100.0107,'radio')}
