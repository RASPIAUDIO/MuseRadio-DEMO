// Run from the workspace root after npm install --prefix build/muse-browser playwright-core
const {chromium}=require('../build/muse-browser/node_modules/playwright-core');
const fs=require('node:fs'), assert=require('node:assert/strict');
const header=fs.readFileSync('targets/muse-radio/RadioV01/MuseSystemPage.h','utf8');
const fixture='<input id="cat"><input id="search"><select id="catalog"><option>FIP</option></select><input id="slot_pick" value="3"><input id="slot_manual"><input id="radio_name"><input id="radio_url"><div class="panel wide"><form action="/radio/defaults"></form></div>';
(async()=>{
 const browser=await chromium.launch({channel:'chrome',headless:true});
 try {
 for(const beta of [false,true]){
  const source=beta?header:header.replace(/#if ENABLE_MUSE_LMS[\s\S]*?#endif/g,'');
  const html=[...source.matchAll(/R"HTML\(([\s\S]*?)\)HTML"/g)].map(m=>m[1]).join('');
  const status={sendspin:{enabled:true,name:'Muse'},audio:{source:'squeezelite',codec:'FLAC',input_rate:44100,output_rate:44100},dsp:{enabled:true,bands:Array(10).fill(0)}};
  if(beta)status.lms={name:'Muse Radio',enabled:true,connected:true,server:'',ram:45000,psram:3000000,rssi:-55,ip:'192.0.2.1',uptime:45,underruns:0};
  const page=await browser.newPage(),errors=[];
  page.setDefaultTimeout(5000);
  page.on('pageerror',e=>errors.push(String(e)));
  await page.route('**/*',async r=>{
    const url=new URL(r.request().url());
    if(url.pathname==='/api/system')return r.fulfill({json:status});
    if(url.pathname==='/api/lms'){
      const form=new URLSearchParams(r.request().postData());
      assert.equal(r.request().headers()['x-muse-settings'],'1');
      status.lms.name=form.get('name');status.lms.enabled=form.get('enabled')==='1';status.lms.server=form.get('server');
      return r.fulfill({json:{ok:true}});
    }
    return r.fulfill({contentType:'text/html',body:url.search?fixture:html});
  });
  await page.goto('http://192.0.2.1/system');
  await page.waitForSelector('#presets #catalog');
  assert.equal(await page.locator('#bands input').count(),10);
  assert.equal(await page.locator('#player').count(),+beta);
  if(beta){
    await page.locator('#lmsName').fill('Studio S3');
    await page.locator('#lmsServer').fill('192.0.2.10');
    await page.locator('#playerForm button').click();
    await page.waitForFunction(()=>document.querySelector('#lmsResult').textContent.startsWith('Saved'));
    await page.goto('http://192.0.2.1/advanced');
    await page.waitForFunction(()=>document.querySelector('#lmsName').value==='Studio S3');
    assert.equal(await page.locator('#lmsServer').inputValue(),'192.0.2.10');
    for(const id of ['player','audio','network','hardware','nvs','console']) assert(await page.locator('#'+id).isVisible(),id);
    for(const width of [390,1200]){
      await page.setViewportSize({width,height:860});
      assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'horizontal overflow '+width);
      await page.screenshot({path:'build/muse-browser/advanced-'+width+'.png',fullPage:true});
    }
  }
  assert.deepEqual(errors,[]);
  console.log(beta?'Beta System, LMS save/readback, Advanced desktop and mobile OK':'r35 System and preset editor OK');
  await page.close();
 }
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
