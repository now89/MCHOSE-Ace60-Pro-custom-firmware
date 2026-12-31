// Runs the page against the firmware's own command handling (sim), through a fake serial port.
const {JSDOM}=require("jsdom"), fs=require('fs'), {spawn}=require('child_process');
const sim=spawn('stdbuf',['-o0','./sim']); let ctrl, sent=[];
const port={ open:async()=>{},
  writable:{getWriter:()=>({write:async b=>{const s=Buffer.from(b).toString().replace(/\r$/,''); sent.push(s); sim.stdin.write(s+'\n');}})},
  readable:{getReader:()=>({read:()=>new Promise(r=>{ sim.stdout.once('data',d=>r({value:new Uint8Array(d),done:false})); })})}};
const errors=[];
const dom=new JSDOM(fs.readFileSync('ace60_config.html','utf8'),{runScripts:'dangerously',pretendToBeVisual:true,
  beforeParse(w){ w.navigator.serial={requestPort:async()=>port}; w.TextEncoder=TextEncoder; w.TextDecoder=TextDecoder; w.addEventListener('error',e=>errors.push(e.message)); w.confirm=()=>true; w.HTMLCanvasElement.prototype.getContext=()=>null; }});
const d=dom.window.document, $=id=>d.getElementById(id), wait=ms=>new Promise(r=>setTimeout(r,ms));
let fail=0; const check=(n,c)=>{ if(!c){fail++;console.log('FAIL',n)} };
const key=t=>[...d.querySelectorAll('.key')].find(e=>e.title===t);
(async()=>{
  $('connect').click(); await wait(600);
  check('connected',$('status').textContent.startsWith('Connected'));
  check('commands',sent.join('|')==='|dump|mon');
  check('live key',key('Esc').classList.contains('down') && key('Esc').querySelector('.fill').style.height.startsWith('58'));
  key('z').click(); key('x').click(); key('Spc').click();
  $('r').value=15; $('a').value=40; $('apply').click(); await wait(600);
  check('per key',sent.includes('z x Spc a=40 r=15 b=50'));
  check('own dots',d.querySelectorAll('.key.own').length===3);
  $('clear').click(); for(const k of d.querySelectorAll('.key')) k.click();
  $('rton').checked=false; $('apply').click(); await wait(2500);
  check('all 61 split',d.querySelectorAll('.key.own').length===61 && sent.every(s=>s.length<=95));
  $('reset').click(); await wait(2500);
  check('reset',d.querySelectorAll('.key.own').length===0);
  $('clear').click(); $('rton').checked=true; $('r').value=30; $('apply').click(); $('sw').value='6'; $('sw').dispatchEvent(new dom.window.Event('change')); await wait(600);
  check('global',sent.includes('a=40 r=30 b=50') || sent.some(s=>/r=30/.test(s)));
  check('sw',sent.includes('sw=6') && $('sw').value==='6');
  check('no errors',errors.length===0 && !$('log').textContent.match(/unknown word|not a valid|TOO LONG/));
  console.log(errors.join(';'),fail,'failures,',sent.length,'commands'); sim.kill(); process.exit(fail?1:0);
})();
