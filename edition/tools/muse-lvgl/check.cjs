// Usage: node check.cjs path/to/Muse-LVGL.html with playwright-core and Chrome.
const {chromium}=require(process.env.PW_CORE||'playwright-core');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {pathToFileURL}=require('node:url');
(async()=>{
const browser=await chromium.launch({channel:'chrome',headless:true});
try {
 const p=await browser.newPage({viewport:{width:1310,height:855}});
 const err=[];
 p.on('pageerror',e=>err.push(e.message));
 p.on('request',req=>{if(/^https?:/.test(req.url()))err.push('External resource '+req.url())});
 await p.goto(pathToFileURL(process.argv[2]).href);
 await p.waitForFunction(()=>window.preview);
 console.log(await p.evaluate(async()=>{
  preview.stop();
  const {m,names,scenes,openScene,press,draw,refs}=preview;
  const check=(v,text)=>{if(!v)throw Error(text)};
  const is=id=>check(names[m._page()]===id,id+' expected. Got '+names[m._page()]);
  const screen=()=>document.querySelector('canvas').getContext('2d').getImageData(0,0,320,240).data;
  for(let {id} of scenes){
    openScene(id);
    check(m._metric(1)===76800,id+' incomplete refresh');
    if(id!=='Dark')check(new Set(screen()).size>10,id+' blank');
  }
  for(const [id,url] of Object.entries(refs)){
    const pic=new Image();pic.src=url;await pic.decode();
    check(pic.naturalWidth===320&&pic.naturalHeight===240,'Bad reference size '+id);
  }
  openScene('Radio');press(1);is('StationList');press(2);is('Radio');
  press(4);is('Usb');press(4);is('Lms');press(2);is('Library');press(3);is('Lms');
  openScene('Radio');press(5);is('Menu');press(1);check(m._metric(6)===1,'Selection');
  press(2);press(3);press(3);is('Radio');
  openScene('Tour');
  for(let z=0;z<6;z++){check(m._metric(4)===z,'Guide step '+z);press(2)}
  is('Radio');
  openScene('Wireless');press(2);check(m._metric(5)===2,'List');press(2);
  check(m._metric(5)===4,'Password');press(4);check(m._metric(5)===4,'Reject invalid');
  for(let i=0;i<8;i++)press(2);
  press(12);const unmasked=screen();press(13);const masked=screen();
  check(masked.some((v,i)=>unmasked[i]!==v),'Password visibility');
  press(4);check(m._metric(5)===6,'Local Wi-Fi flow');
  press(2);check(m._metric(4)===0,'Wi-Fi to guide');
  openScene('Update');press(2);is('Confirm');press(6);is('Radio');
  openScene('Update');press(2);press(2);is('Downloading');press(2);is('Done');
  openScene('Multi');press(2);let a=m._metric(7);press(2);check(a!==m._metric(7),'Multiroom');
  openScene('Equalizer');press(2);const old=screen();press(1);const edited=screen();
  check(edited.some((v,i)=>old[i]!==v),'Band change');press(2);press(3);press(4);
  openScene('Radio');
  const start=screen();draw(false);let touched=m._metric(1);const end=screen();
  let changed=0;
  for(let i=0;i<76800;i++)if([0,1,2].some(k=>start[i*4+k]!==end[i*4+k])){
    check(i%320<151&&i/320>=119&&i/320<195,'Stray pixel');changed++;
  }
  check(changed>0&&touched<76800,'Partial refresh');
  for(let i=0;i<240;i++){m._show(names.indexOf(scenes[(17*i)%scenes.length].id));m._paint(0);}
  return {views:scenes.length,refs:Object.keys(refs).length,lvglPeak:m._metric(0),dirty:touched,changed};
 }));
 await p.reload();await p.waitForFunction(()=>window.preview);
 await p.evaluate(()=>preview.stop());
 await p.locator('.tap').hover();await p.mouse.down();await p.waitForTimeout(1320);await p.mouse.up();
 assert.equal(await p.locator('h1').textContent(),'Réglages');
 await p.keyboard.press('ArrowDown');assert.equal(await p.evaluate(()=>preview.m._metric(6)),1);
 await p.keyboard.press('Enter');await p.keyboard.press('Escape');
 await p.locator('[data-id=Radio]').click();
 await p.locator('#compare').click();
 assert(await p.locator('#old').isVisible());assert(await p.locator('canvas').isVisible());
 for(let w of [1280,820,390,320]) {
  await p.setViewportSize({width:w,height:820});
  for(let i=0;i<2;i++){
   const over=await p.evaluate(()=>document.documentElement.scrollWidth-innerWidth);
   assert.equal(over,0,'Horizontal overflow at '+w);
   await p.locator('#compare').click();
  }
 }
 assert.deepEqual(err,[]);
 console.log('Offline Chrome display and navigation checks passed.');
}finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});