// Capture the 320 x 240 framebuffer at native scale on two presentation sheets.
const {chromium}=require(process.env.PW_CORE||'playwright-core');
const fs=require('node:fs');
const path=require('node:path');
(async()=>{
 const b=await chromium.launch({channel:'chrome',headless:true});
 try {
  const p=await b.newPage();
  const file=path.resolve(process.argv[2]);
  await p.goto(require('node:url').pathToFileURL(file).href);
  await p.waitForFunction(()=>window.preview);
  for(const compare of [false,true]){
   const png=await p.evaluate(async compare=>{
    const {openScene,refs,stop}=preview;stop();
    const c=document.createElement('canvas'),g=c.getContext('2d');
    const list=compare?['NoArt','Menu','Equalizer','Tour']:['Radio','Lms','Vu','Menu','Equalizer','Multi','Listen','Timer','Confirm'];
    const columns=compare?2:3,rows=compare?4:3;
    c.width=columns*340+36;c.height=rows*260+110;
    g.fillStyle='#e9efed';g.fillRect(0,0,c.width,c.height);
    function text(s,x,y,px,weight=600,col='#162e2c'){
      g.font=weight+' '+px+'px "Segoe UI",sans-serif';g.fillStyle=col;g.fillText(s,x,y)
    }
    text('Muse Radio',28,44,28,700);
    text(compare?'L’interface en regard':'LVGL    /    Sélection d’écrans',c.width-(compare?190:280),41,18,600,'#3b5f5a');
    if(compare){
      text('B61    /    Simulateur TFT',28,80,16);
      text('Proposition    /    LVGL',368,80,16,700,'#06785d');
    }else text('Prototype interactif     ·     320 × 240 pixels     ·     Rendu RGB565',28,78,15,500,'#40665f');
    async function place(id,col,row,isOriginal){
      const x=28+340*col,y=98+260*row;
      if(isOriginal){const pic=new Image();pic.src=refs[id];await pic.decode();g.drawImage(pic,x,y)}
      else {openScene(id);g.drawImage(document.querySelector('canvas'),x,y)}
    }
    for(let i=0;i<list.length;i++){
      if(compare)await place(list[i],0,i,true);
      await place(list[i],compare?1:i%3,compare?i:Math.floor(i/3),false);
    }
    return c.toDataURL();
   },compare);
   fs.writeFileSync(path.join(path.dirname(file),compare?'Avant-apres.png':'Ecrans-LVGL.png'),Buffer.from(png.split(',')[1],'base64'));
  }
 } finally {await b.close()}
})().catch(err=>{console.error(err);process.exitCode=1});