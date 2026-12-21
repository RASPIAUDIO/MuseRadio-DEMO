// node startup_editor.cjs PATH_TO_SERIALCONFIG EMPTY_OUTPUT_DIR
// Playwright Core plus desktop Chrome. All transport responses are synthetic.
const {chromium}=require('playwright-core');
const path=require('node:path');
const fs=require('fs'),assert=require('node:assert/strict');
const out=path.resolve(process.argv[3])+path.sep;
assert.equal(fs.readdirSync(out).length,0,'Choose an empty test directory');
const base=path.resolve(__dirname,'../../targets/muse-radio/RadioV01')+path.sep;
const read=f=>fs.readFileSync(f,'utf8');
const src=read(base+'MuseSystemPage.h').replace('#include "MuseStartupPage.h"',read(base+'MuseStartupPage.h'));
const html=Array.from(src.matchAll(/R"HTML\(([\s\S]*?)\)HTML"/g),m=>m[1]).join('');
fs.writeFileSync(out+'system.html',html);
const url='http://127.0.0.1:8493'; // intercepted, no listening service
const frame=read(path.resolve(process.argv[2],'frame-runtime.js'));
let last,parts=[],saved,crc=0;
function reply(path,body) {
 if(path!='/api/startup-image')return {status:200,body:'{}',contentType:'application/json'};
 const m=Object.fromEntries(new URLSearchParams(body));assert(body.length<10239);
 let data={};
 if(m.op=='start'){parts=[];last=m;data={id:123}}
 if(m.op=='part'){const b=Buffer.from(m.data,'base64url');assert.equal(+m.offset,Buffer.concat(parts).length);parts.push(b);data={next:+m.offset+b.length}}
 if(m.op=='finish'){saved=Buffer.concat(parts);assert.equal(saved.length,+last.size);crc=Number(last.crc);}
 if(m.op=='read'){data={data:saved.subarray(+m.offset,+m.offset+1536).toString('base64')}}
 if(m.op=='reset'){saved=null;crc=0}
 if(['info','reset','finish'].includes(m.op))data={size:saved?.length||0,crc};
 return {status:200,body:JSON.stringify(data),contentType:'application/json'};
}
(async()=>{
const browser=await chromium.launch({channel:'chrome',headless:true});
try{
 for(const usb of [false,true]){
 const page=await browser.newPage({viewport:{width:980,height:850}});
 page.setDefaultTimeout(5800);
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 page.on('console',m=>{if(m.type()=='error')console.log(m.text().slice(0,115))});
 page.on('dialog',d=>d.accept());
 await page.exposeFunction('backend',reply);
 await page.route('**/*',route=>{
  const r=route.request(),u=new URL(r.url());
  if(u.pathname=='/')return route.fulfill({contentType:'text/html',body:usb?'<iframe sandbox="allow-scripts allow-forms allow-modals" style="border:none;width:100%;height:810px"></iframe>':html});
  const result=reply(u.pathname,r.postData()||'');return route.fulfill(result)
 });
 await page.goto(url);
 const png=await page.evaluate(()=>{
  const a=document.createElement('canvas');a.width=960;a.height=480;const c=a.getContext('2d');
  const g=c.createLinearGradient(0,80,0,390);
  g.addColorStop(0,'#26204e');g.addColorStop(.63,'#e35e68');g.addColorStop(1,'#ffb665');
  c.fillStyle=g;c.fillRect(0,0,960,480);
  c.fillStyle='#ffdc96';c.beginPath();c.arc(615,248,99,0,Math.PI*2);c.fill();
  for(let j=0;j<4;j++){c.beginPath();c.moveTo(0,480);
  for(let x=0;x<=960;x+=6)c.lineTo(x,264+j*42+Math.sin(x*.013+j*7.7)*37+Math.cos(x*.033+j*10)*10);
  c.lineTo(960,480);c.fillStyle=['#a63951','#69264a','#382044','#12132e'][j];c.fill()}
  c.fillStyle='#fff6df';c.font='bold 92px Arial';c.fillText('MUSE',230,178);
  c.font='bold 24px Arial';c.fillText('R A D I O    /    0 1',235,216);
  return a.toDataURL();
 });
 fs.writeFileSync(out+'test.png',Buffer.from(png.split(',')[1],'base64'));
 if(usb){
  await page.evaluate(({html,frame})=>{
   const doc=new DOMParser().parseFromString(html,'text/html');
   const guard=doc.createElement('meta');guard.httpEquiv='Content-Security-Policy';guard.content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; connect-src 'none'; form-action 'none'; base-uri 'none'";
   const b=doc.createElement('script');b.textContent='window.serialSettingsContext={channel:"mock",path:"/system"};\n'+frame;
   doc.head.prepend(guard,b);window.addEventListener('message',async event=>{
    const m=event.data;
    if(m.type==='serial-settings-request'){
     const value=await window.backend(m.path,m.body);
     event.source.postMessage({type:'serial-settings-response',id:m.id,channel:m.channel,value},'*');
    }
   });
   document.querySelector('iframe').srcdoc='<!doctype html>'+doc.documentElement.outerHTML;
  },{html,frame});
 }
 const f=usb?page.frameLocator('iframe'):page;
 const el=s=>f.locator('#boot'+s);
 const wait=s=>f.getByText(s,{exact:false}).first().waitFor();
 await f.locator('#startup summary').click();await wait('uses its original logo');
 // Portrait photo, mobile WebP, or a transparent logo. Fit preserves the full
 // subject on black. Fill should take the center without stretching.
 for(const type of ['jpeg','webp','png']){
  const encoded=await page.evaluate(type=>{
    const a=document.createElement('canvas');a.width=400;a.height=800;
    const c=a.getContext('2d');c.fillStyle='#ff4010';c.fillRect(0,200,400,400);
    return a.toDataURL('image/'+type);
  },type);
  await el('File').setInputFiles({name:'portrait.'+type,mimeType:'image/'+type,buffer:Buffer.from(encoded.split(',')[1],'base64')});
  await wait('Preview ready');
  const red=()=>el('Preview').evaluate(c=>[10,160,310].map(x=>c.getContext('2d').getImageData(x,120,1,1).data[0]>220));
  assert.deepEqual(await red(),[true,true,true]);
  await el('Fit').click();await wait('Preview ready');
  assert.deepEqual(await red(),[false,true,false]);
  await el('Zoom').focus();await el('Zoom').press('End');await wait('Preview ready');
  assert.deepEqual(await red(),[true,true,true]);
 }
 console.log('PASS portrait JPEG, WebP, transparent PNG, black margins and 400% zoom');
 await el('File').setInputFiles(out+'test.png');
 await wait('Preview ready');
 await el('Fit').click();await wait('Preview ready');
 await el('Fill').click();await wait('Preview ready');
 await el('Zoom').focus();await el('Zoom').press('ArrowRight');await wait('Preview ready');
 const pixels=()=>el('Preview').evaluate(c=>c.toDataURL());
 const before=await pixels();
 const b=await el('Preview').boundingBox();
 await page.mouse.move(b.x+105,b.y+80);await page.mouse.down();await page.mouse.move(b.x+121,b.y+80,{steps:4});await page.mouse.up();
 await wait('Preview ready');assert.notEqual(before,await pixels());
 assert.equal(await f.locator('#startup input[type=range]').count(),1);
 assert.equal(await el('Quality').count(),0);
 const chosen=await pixels();
 await f.locator('#startup').screenshot({path:out+(usb?'usb':'wifi')+'.png'});
 await el('Save').click();await wait('Your new image will appear');
 assert(saved.length>1536);fs.writeFileSync(out+'chosen.jpg',saved);
 await el('Saved').click();await wait('Saved startup image.');
 assert.equal(chosen,await pixels());
 console.log('PASS',usb?'USB frame':'Wi-Fi','drag/zoom/fit, automatic JPEG, saved and read back',saved.length,'bytes, CRC',crc);
 if(!usb){await page.setViewportSize({width:390,height:840});
 assert(await page.locator('#startup').evaluate(n=>n.scrollWidth<=n.clientWidth+1));await page.locator('#startup').screenshot({path:out+'mobile.png'});}
 await el('Reset').click();await wait('Original logo restored');assert(!saved);
 console.log('PASS reset');
 // A high-entropy image forces the automatic size fallback.
 const stress=await page.evaluate(()=>{
  const a=document.createElement('canvas');a.width=320;a.height=240;
  const c=a.getContext('2d'),img=c.createImageData(320,240);
  crypto.getRandomValues(img.data.subarray(0,60000));
  for(let i=60000;i<img.data.length;i+=60000)crypto.getRandomValues(img.data.subarray(i,i+60000));
  for(let i=3;i<img.data.length;i+=4)img.data[i]=255;
  c.putImageData(img,0,0);
  return [a.toDataURL(),atob(a.toDataURL('image/jpeg',.84).split(',')[1]).length];
 });
 assert(stress[1]>49152);
 await el('File').setInputFiles({name:'stress.png',mimeType:'image/png',buffer:Buffer.from(stress[0].split(',')[1],'base64')});
 await wait('Preview ready');
 const compressed=await pixels();
 await el('Save').click();await wait('Your new image will appear');
 assert(saved.length<=49152);fs.writeFileSync(out+'stress.jpg',saved);
 console.log('PASS automatic size reduction',stress[1],saved.length);
 await el('Saved').click();await wait('Saved startup image.');
 assert.equal(compressed,await pixels());
 await el('Reset').click();await wait('Original logo restored');assert(!saved);

 assert.deepEqual(errors,[]);await page.close();
 }
}finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
