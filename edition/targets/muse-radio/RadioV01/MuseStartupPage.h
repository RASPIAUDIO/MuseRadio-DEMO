// Included as part of museSystemPage on the radio and through Web Serial.
R"HTML(
<section id="startup">
<style>
#startup summary{display:flex;align-items:center;gap:12px;cursor:pointer;list-style:none}
#startup summary::-webkit-details-marker{display:none}
#startup summary:after{content:'+';font-size:24px;color:#8ad6ff;margin-left:auto}
#startup details[open] summary:after{content:'−'}
#startup summary svg{background:#163854;padding:10px;border-radius:10px;flex:none;color:#86d3ff}
#startup strong{display:block;font-size:1.15rem}
#startup small{font-size:.87rem;color:#bacbe0}
#bootEditor{display:grid;grid-template-columns:minmax(0,320px) minmax(0,1fr);gap:22px;margin-top:18px}
#bootFrame{position:relative;overflow:hidden;border-radius:7px;box-shadow:0 0 0 1px #52667f;background:#080f1c}
#bootPreview{display:block;width:100%;height:auto}
#bootPreview.active{cursor:grab;touch-action:none}
#bootPreview.active:active{cursor:grabbing}
#bootPreview:focus-visible{outline:2px solid #68d2ff;outline-offset:-2px}
#bootEmpty{position:absolute;inset:0;display:grid;place-content:center;text-align:center;gap:5px;color:#94aac6;pointer-events:none}
#bootEmpty[hidden]{display:none}
#bootEmpty b{color:#d8e6f6;font-size:1.02rem}
#bootEditor figure{margin:0;max-width:320px}
#bootEditor figcaption,#bootEditor label{display:flex;justify-content:space-between;align-items:center;gap:6px;flex-wrap:wrap}
#bootEditor figcaption{font-size:.82rem;color:#adc2d8;margin-top:9px}
#startup fieldset{margin:0;padding:0;border:0;min-width:0}
#startup input[type=range]{width:100%;margin:1px 0}
#startup label{font-size:.92rem;margin:10px 0 0}
#startup button{font-size:.91rem;min-height:36px}
#startup button:disabled{opacity:.5;cursor:default}
#startup button[data-selected=true]{border-color:#72cfff;color:#8cdcff;background:#173c56}
#startup .actions{margin:0 0 9px}
#bootSaveRow{border-top:1px solid #374961;margin-top:17px;padding-top:14px;display:flex;flex-wrap:wrap;gap:10px;align-items:center}
#bootMessage{display:block;color:#a6e8d2;font-size:.92rem;margin-top:9px}
#bootMessage.error{color:#ffc49f}
#startup progress{width:100%;accent-color:#66d5b6}
@media(max-width:680px){#bootEditor{grid-template-columns:1fr;gap:12px}#bootEditor figure{width:100%;margin:auto}}
</style>
<details id="bootPanel"><summary>
<svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><rect x="2" y="4" width="20" height="16" rx="3"/><circle cx="8" cy="9" r="1.6"/><path d="m3 17 5-4 3 2 5-6 6 7"/></svg>
<span><strong>Startup image</strong><small>Personalize the first two seconds of startup.</small></span></summary>
<div id="bootEditor">
<figure><div id="bootFrame">
<canvas id="bootPreview" width="320" height="240" aria-label="Startup preview. Drag or use arrow keys to position your picture."></canvas>
<div id="bootEmpty"><b>Choose an image</b><small>JPEG, PNG or WebP</small></div>
</div><figcaption><span>320 × 240 px · 4:3</span><span id="bootSize">48 KiB max</span></figcaption></figure>
<fieldset id="bootControls">
<input id="bootFile" type="file" accept="image/png,image/jpeg,image/webp" hidden>
<div class="actions"><button id="bootPick" type="button">Choose image…</button><button type="button" id="bootSaved" hidden>View saved</button></div>
<fieldset id="bootAdjust" disabled>
<div class="actions"><button id="bootFill" type="button" data-selected="true">Fill</button><button id="bootFit" type="button">Fit</button><button id="bootCenter" type="button">Center</button></div>
<label for="bootZoom">Zoom <span id="bootZoomVal">100%</span></label>
<input id="bootZoom" type="range" min="100" max="400" value="100" step="1">
</fieldset>
<small>Drag to crop. Choose Fit to keep the whole picture on a black background.</small>
</fieldset></div>
<div id="bootSaveRow"><button class="primary" type="button" disabled id="bootSave">Save to radio</button>
<button type="button" id="bootReset" disabled>Restore original logo</button></div>
<progress id="bootProgress" hidden></progress>
<output id="bootMessage" aria-live="polite"></output>
<small>Resized in your browser. Only the small JPEG goes to your Muse. Changes appear at the next restart.</small>
</details></section>
<script>
document.addEventListener('DOMContentLoaded',()=>{
 const $=name=>document.getElementById('boot'+name);
 const canvas=$('Preview'), ctx=canvas.getContext('2d',{willReadFrequently:true});
 const source=document.createElement('canvas');source.width=320;source.height=240;
 const draw=source.getContext('2d',{willReadFrequently:true});
 const api=(op,args={})=>request('/api/startup-image',{op,...args});
 const message=(text,error=false)=>note('bootMessage',text,error);
 const max=48*1024, step=1536;
 let image=null, result=null, saved=null, fit=false, busy=false, dx=0,dy=0,drag=null,job=0,timer;
 const scale=()=> (fit?Math.min:Math.max)(320/image.width,240/image.height)*Number($('Zoom').value)/100;
 function controls(){
  $('Controls').disabled=busy;$('Adjust').disabled=!image;
  $('Saved').hidden=!saved?.size;$('Reset').disabled=busy||!saved?.size;
  $('Save').disabled=busy||!result||result.length>max;
  canvas.classList.toggle('active',!!image&&!busy);canvas.tabIndex=image&&!busy?0:-1;
 }
 function checksum(bytes){
  let c=-1;
  for(const b of bytes){c^=b;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0)}
  return (~c)>>>0;
 }
 function size(bytes){$('Size').textContent=(bytes.length/1024).toFixed(1)+' / 48 KiB'}
 function failure(e){message(e.message||'Please try again.',true)}
 async function lock(task){
  if(busy)return;
  busy=true;drag=null;controls();
  try{await task()}catch(e){failure(e)}
  finally{busy=false;$('Progress').hidden=true;controls()}
 }
 function progress(n,total){$('Progress').max=total;$('Progress').value=n;$('Progress').hidden=false}
 function stop(){
  ++job;clearTimeout(timer);image?.close();image=result=null;
  ctx.clearRect(0,0,320,240);$('Empty').hidden=false;$('Size').textContent='48 KiB max';controls();
 }
 // Preview the compressed result in the panel's RGB565 colour depth.
 async function display(bytes,id){
  const decoded=await createImageBitmap(new Blob([bytes],{type:'image/jpeg'}));
  try{
   if(id!==job)return;
   ctx.drawImage(decoded,0,0);
   const pixels=ctx.getImageData(0,0,320,240),p=pixels.data;
   for(let i=0;i<p.length;i+=4){
    p[i]=(p[i]&248)|(p[i]>>5);p[i+1]=(p[i+1]&252)|(p[i+1]>>6);p[i+2]=(p[i+2]&248)|(p[i+2]>>5);
   }
   ctx.putImageData(pixels,0,0);$('Empty').hidden=true;size(bytes)
  }finally{decoded.close()}
 }
 async function encode(id){
  // Keep the 320 x 240 crop intact. Only compress more when needed.
  for(const quality of [.84,.80,.76,.72,.68,.64,.58,.50,.40,.25]){
   const blob=await new Promise(resolve=>source.toBlob(resolve,'image/jpeg',quality));
   if(id!==job)return;
   if(!blob||blob.type!=='image/jpeg')throw Error('JPEG conversion is unavailable.');
   if(blob.size>max)continue;
   const bytes=new Uint8Array(await blob.arrayBuffer());
   if(id!==job)return;
   await display(bytes,id);if(id!==job)return;
   result=bytes;controls();
   message('Preview ready. Save to apply on the next restart.');
   return;
  }
  throw Error('Could not fit this image. Try a different crop.');
 }
 function paint(){
  if(!image||busy)return;
  const w=image.width*scale(),h=image.height*scale();
  const clamp=(n,span)=>Math.min(span,Math.max(-span,n));
  dx=clamp(dx,Math.max(0,(w-320)/2));dy=clamp(dy,Math.max(0,(h-240)/2));
  draw.fillStyle='#000';draw.fillRect(0,0,320,240);draw.imageSmoothingQuality='high';
  draw.drawImage(image,(320-w)/2+dx,(240-h)/2+dy,w,h);
  ctx.drawImage(source,0,0);$('Empty').hidden=true;
  $('ZoomVal').textContent=$('Zoom').value+'%';
  $('Fit').dataset.selected=String(fit);$('Fill').dataset.selected=String(!fit);
  message('');result=null;controls();clearTimeout(timer);
  const id=++job;timer=setTimeout(()=>encode(id).catch(e=>{if(id===job)failure(e)}),95);
 }
 function mode(next){fit=next;dx=dy=0;$('Zoom').value=100;paint()}
 $('Pick').onclick=()=>$('File').click();
 $('File').onchange=async e=>{
  const f=e.target.files[0];e.target.value='';if(!f||busy)return;
  let loaded=false;
  await lock(async()=>{
   if(!['image/jpeg','image/webp','image/png'].includes(f.type)||f.size>16*1024*1024)
    throw Error('Use a JPEG, PNG or WebP file up to 16 MiB.');
   const picture=await createImageBitmap(f,{imageOrientation:'from-image'});
   stop();image=picture;loaded=true;
  });
  if(loaded)mode(false);
 };
 $('Zoom').oninput=paint;
 $('Fill').onclick=()=>mode(false);$('Fit').onclick=()=>mode(true);
 $('Center').onclick=()=>{dx=dy=0;paint()};
 canvas.onpointerdown=e=>{
  if(!image||busy||drag)return;
  canvas.setPointerCapture(e.pointerId);drag={id:e.pointerId,x:e.clientX,y:e.clientY,dx,dy};
 };
 canvas.onpointermove=e=>{
  if(drag?.id!==e.pointerId)return;
  const rect=canvas.getBoundingClientRect();
  dx=drag.dx+(e.clientX-drag.x)*320/rect.width;dy=drag.dy+(e.clientY-drag.y)*240/rect.height;paint();
 };
 canvas.onlostpointercapture=canvas.onpointerup=canvas.onpointercancel=()=>{drag=null};
 canvas.onkeydown=e=>{
  if(!image||busy||!['ArrowDown','ArrowUp','ArrowLeft','ArrowRight'].includes(e.key))return;
  e.preventDefault();const n=e.shiftKey?10:1;
  dx+=n*((e.key==='ArrowRight')-(e.key==='ArrowLeft'));
  dy+=n*((e.key==='ArrowDown')-(e.key==='ArrowUp'));paint();
 };
 $('Panel').ontoggle=()=>{
  if(!$('Panel').open||busy||image)return;
  lock(async()=>{
   saved=await api('info');
   message(saved.size?'A custom startup image is saved.':'Your Muse uses its original logo.');
  });
 };
 $('Save').onclick=()=>lock(async()=>{
  const bytes=result,crc=checksum(bytes);
  message('Sending image…');progress(0,bytes.length);
  const {id}=await api('start',{size:bytes.length,crc});
  for(let offset=0;offset<bytes.length;offset+=step){
   const part=bytes.subarray(offset,offset+step);
   const data=btoa(String.fromCharCode(...part)).replaceAll('+','-').replaceAll('/','_');
   const {next}=await api('part',{id,offset,data});
   if(next!==offset+part.length)throw Error('Transfer interrupted. Please save again.');
   progress(next,bytes.length);
  }
  saved=await api('finish',{id});
  if(saved.size!==bytes.length||saved.crc!==crc)throw Error('Could not verify the saved image.');
  result=null;message('Saved. Your new image will appear at the next restart.');
 });
 $('Saved').onclick=()=>lock(async()=>{
  saved=await api('info');
  if(!saved.size||saved.size>max)throw Error('No saved image.');
  const bytes=new Uint8Array(saved.size);
  message('Loading from radio…');progress(0,bytes.length);
  for(let offset=0;offset<bytes.length;offset+=step){
   const {data}=await api('read',{offset,crc:saved.crc});
   const block=Uint8Array.from(atob(data),c=>c.charCodeAt(0));
   bytes.set(block,offset);progress(offset+block.length,bytes.length);
  }
  if(checksum(bytes)!==saved.crc)throw Error('Could not verify the image.');
  stop();await display(bytes,job);message('Saved startup image.');
 });
 $('Reset').onclick=()=>{
  if(!confirm('Remove your saved image and use the original Muse logo at the next restart?'))return;
  lock(async()=>{saved=await api('reset');stop();message('Original logo restored for the next restart.')});
 };
});
</script>
)HTML"
