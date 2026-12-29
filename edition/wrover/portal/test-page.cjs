// Run with node + playwright-core + Chrome. All network and serial replies
// are synthetic, including the temporary Sendspin code. No device is opened.
const {chromium} = require('playwright-core');
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');

const raw = fs.readFileSync(path.join(__dirname,'PortalPage.h'),'utf8');
const html = raw.split('R"HTML(')[1].split(')HTML"')[0];
const bridge = fs.readFileSync(path.join(__dirname,'../../web/SerialConfig/frame-runtime.js'),'utf8');

async function run(browser, serial, model) {
  const mncast=model==='MnCast';
  const page = await browser.newPage({viewport:{width:360,height:720}});
  try {
    page.setDefaultTimeout(4500);
    const errors = [], sent = [];
    page.on('pageerror', e => errors.push(e.message));
    const data = {
      network:{connected:true,joining:false,ip:'192.0.2.20'},
      model, firmware:'B64',
      update:{state:'idle',version:64,latest:0,error:'',bytes:0},
      audio:{source:'radio',volume:36,preset:0,station:'Example',stopped:false,profile:0},
      presets:[{name:'Example',url:'https://test.invalid/fm'},{name:'Second',url:'https://test.invalid/next'}],
      lms:{enabled:true,connected:false,server:''}
    };
    if(model==='Muse Luxe')Object.assign(data,{led:10,battery_mv:3870});
    if(mncast)Object.assign(data,{optical:false,optical_active:false,led:10});
    if(serial)data.group={enabled:true,sharing:false,receiving:false,state:'Ready',scanning:false,peers:[],route:0};
    function reply(method, route, body) {
      if(method==='GET') {
        assert.equal(route,'/status.json');
        return data;
      }
      const fields=Object.fromEntries(new URLSearchParams(body));
      assert.equal(route,fields.action==='wifi'?'/connect.json':'/config.json');
      sent.push(fields);
      if(fields.action==='update-check')data.update.state='checking';
      if(fields.action==='update-install'){
        assert.equal(data.update.state,'available');
        assert.equal(fields.version,String(data.update.latest));
        data.update.state='restarting';
      }
      if(fields.volume)data.audio.volume=+fields.volume;
      if((mncast || model==='Muse Luxe') && 'led' in fields)data.led=+fields.led;
      if(fields.profile)data.audio.profile=+fields.profile;
      if('optical' in fields){
        assert(mncast);
        assert(['0','1'].includes(fields.optical));
        data.optical=fields.optical==='1';
      }
      if(fields.active)data.audio.stopped=fields.active==='0';
      if(fields.command==='scan'){data.group.peers=['Muse-12ABC','Muse-AC531'];data.group.scanning=true}
      if(fields.command==='route')data.group.route=+fields.index;
      if(fields.command==='discover')data.group.enabled=fields.index==='1';
      if(fields.command==='share'){data.group.sharing=true;data.group.scanning=false}
      if(fields.command==='stop')data.group.sharing=false;
      if(fields.action==='pairing'){assert(serial);return {pin:'123456'}}
      return {ok:true};
    }
    await page.route('**/*',route=>{
      const req=route.request(), url=new URL(req.url());
      if(url.origin!=='http://settings.invalid')return route.abort();
      if(url.pathname==='/')return route.fulfill({contentType:'text/html',body:serial?'<body></body>':html});
      if(url.pathname==='/favicon.ico')return route.fulfill({status:204});
      assert(!serial);
      if(req.method()==='POST')assert.equal(req.headers()['x-muse-settings'],'1');
      return route.fulfill({json:reply(req.method(),url.pathname,req.postData())});
    });
    let ui=page;
    await page.goto('http://settings.invalid/');
    if(serial){
      await page.exposeFunction('serialReply',reply);
      await page.evaluate(({source,bridge})=>{
        const iframe=document.createElement('iframe');
        iframe.sandbox='allow-scripts allow-forms allow-modals';
        iframe.width='335';
        iframe.height='650';
        window.addEventListener('message',async event=>{
          if(event.source!==iframe.contentWindow || event.data.type!=='serial-settings-request')return;
          const {channel,id,method,path,body}=event.data;
          const value={status:200,contentType:'application/json',body:JSON.stringify(await window.serialReply(method,path,body))};
          iframe.contentWindow.postMessage({channel,id,type:'serial-settings-response',value},'*');
        });
        iframe.srcdoc=source.replace('<head>', '<head><script>window.serialSettingsContext={path:"/",channel:"test"};'+bridge+'</script>');
        document.body.append(iframe);
      },{source:html,bridge});
      ui=page.frameLocator('iframe');
    }
    const at = id=>ui.locator('#'+id);
    await at('play').waitFor();
    await ui.getByText(data.model,{exact:true}).waitFor();
    assert.equal(await at('vol').textContent(),'36');
    // Both classic boards use a USB-to-UART adapter. It cannot play audio.
    assert.doesNotMatch(await ui.locator('body').innerText(),/Spotify|USB audio/i);
    assert.equal(await at('optical').isVisible(),mncast);
    for (const id of mncast?['profile','preset','optical']:['profile','preset']) {
      assert(await at(id).evaluate(node => {
        const style=getComputedStyle(node);
        return node.selectedOptions[0]?.textContent && style.color !== style.backgroundColor;
      }), 'A selected value must remain visible on the dark playback card');
    }
    assert.equal(await at('pairing').isVisible(),serial);
    assert.equal(await at('group').isVisible(),serial);
    assert(await at('model').evaluate(node => node.ownerDocument.documentElement.scrollWidth <= node.ownerDocument.documentElement.clientWidth));
    async function last(action,fields){
      const deadline=Date.now()+4000;
      while(!sent.length && Date.now()<deadline)await page.waitForTimeout(20);
      assert.deepEqual(sent.shift(),{action,...fields});
      await page.waitForTimeout(70);
    }
    if(mncast || model==='Muse Luxe'){
      assert(await at('light').isVisible());
      assert.equal(await at('brightness').textContent(),'10%');
      if(!mncast)assert.match(await at('battery').textContent(),/3\.87 V/);
      for(const [key,value,label] of [['Home','0','Off'],['End','100','100%']]){
        await at('led').press(key);
        await last('sound',{led:value});
        assert.equal(await at('brightness').textContent(),label);
        assert.equal(await at('vol').textContent(),'36');
      }
    }
    if(mncast){
      assert.equal(await at('optical').inputValue(),'0');
      assert.match(await at('outState').textContent(),/Analog \(DAC\)$/);
      await at('optical').selectOption('1');
      await last('sound',{optical:'1'});
      assert.equal(await at('optical').inputValue(),'1');
      assert.match(await at('outState').textContent(),/Analog \(DAC\).*Restart MnCast/);
      data.optical_active=data.optical; // Emulate successful restart and status refresh.
    }
    await at('play').click();
    await last('pick',{active:'0'});
    if(mncast){
      assert.match(await at('outState').textContent(),/Optical \(S\/PDIF\)$/);
      await at('optical').selectOption('0');
      await last('sound',{optical:'0'});
      assert.equal(await at('optical').inputValue(),'0');
      assert.match(await at('outState').textContent(),/Optical \(S\/PDIF\).*Restart MnCast/);
      await at('optical').selectOption('1');
      await last('sound',{optical:'1'});
      assert.doesNotMatch(await at('outState').textContent(),/Restart/);
    }
    await at('profile').selectOption('2');
    await last('sound',{profile:'2'});
    await at('volume').press('ArrowRight');
    await last('sound',{volume:'37'});
    await at('preset').selectOption('1');
    assert.equal(await at('name').inputValue(),'Second');
    await at('name').fill('Été & 80s <b>x</b>');
    await at('url').fill('https://test.invalid/fm?a=1&b=2');
    await at('save').click();
    await last('save',{preset:'1',name:'Été & 80s <b>x</b>',url:'https://test.invalid/fm?a=1&b=2'});
    assert.equal(await ui.locator('b').count(),0);
    await at('tune').click();
    await last('pick',{preset:'1'});
    await at('server').fill('test.invalid');
    await at('apply').click();
    await last('lms',{enabled:'1',server:'test.invalid'});
    await at('ssid').fill('Virtual Wi-Fi');
    await at('pass').fill('demo&subject');
    assert.equal(await at('pass').getAttribute('type'),'password');
    await at('show').check();
    assert.equal(await at('pass').getAttribute('type'),'text');
    await ui.getByRole('button',{name:'Connect',exact:true}).click();
    await last('wifi',{ssid:'Virtual Wi-Fi',pass:'demo&subject'});
    assert.equal(await at('pass').inputValue(),'');
    assert.equal(await at('pass').getAttribute('type'),'password');
    if(serial){
      await ui.locator('#group summary').click();
      assert(!await at('player').isVisible());
      await at('discover').uncheck();
      await last('group',{command:'discover',index:'0'});
      await at('route').selectOption('2');
      await last('group',{command:'route',index:'2'});
      await at('scan').click();
      await last('group',{command:'scan'});
      await at('peer').selectOption('1');
      await at('share').click();
      await last('group',{command:'share',index:'1',peer:'Muse-AC531'});
      assert(!await at('player').isVisible());
      assert(!await at('share').isVisible());
      await at('stop').click();
      await last('group',{command:'stop'});
      await at('request').click();
      await last('pairing',{});
      assert.equal(await at('code').textContent(),'123456');
      await ui.getByText('123456').waitFor({state:'hidden',timeout:11500});
    }
    // Polling the local status must never check GitHub or initiate an install.
    async function update(state,patch={}){
      Object.assign(data.update,{state},patch);
      await at('updates').evaluate(()=>window.refresh());
    }
    assert.match(await at('installed').textContent(),/B64/);
    await update('unsupported');
    assert(await at('checkUpdate').isDisabled());
    assert.match(await at('updateState').textContent(),/migration over USB/);
    data.network.connected=false;
    await update('idle');
    assert(await at('checkUpdate').isDisabled());
    assert.match(await at('updateState').textContent(),/Wi-Fi/);
    data.network.connected=true;
    await update('idle');
    assert.deepEqual(sent,[]);
    await at('checkUpdate').click();
    await last('update-check',{});
    assert(await at('checkUpdate').isDisabled());
    assert.match(await at('updateState').textContent(),/Checking GitHub/);
    await update('error',{error:'Cannot read <b>GitHub</b>'});
    assert.match(await at('updateState').textContent(),/<b>GitHub/);
    assert.equal(await ui.locator('b').count(),0);
    assert(await at('checkUpdate').isEnabled());
    await update('current');
    assert.match(await at('updateState').textContent(),/up to date/);
    if(mncast) {
      await update('current',{version:75,published:74,automatic:true});
      assert.match(await at('updateState').textContent(),/GitHub offers B74.*newer/);
      assert(!await at('reviewUpdate').isVisible());
      await update('current',{version:64,published:64,automatic:false});
    }
    await update('available',{latest:64,bytes:1234});
    assert(!await at('reviewUpdate').isVisible());
    await update('available',{latest:65});
    assert.match(await at('updateState').textContent(),/B65.*2 KiB/);
    assert(!await at('installUpdate').isVisible());
    await at('reviewUpdate').click();
    assert.equal(await at('installUpdate').textContent(),'Install B65');
    await at('cancelUpdate').click();
    assert(!await at('installUpdate').isVisible());
    await at('reviewUpdate').click();
    await update('available',{latest:66});
    assert(!await at('installUpdate').isVisible(),'A changed offer must invalidate confirmation');
    await at('reviewUpdate').click();
    assert.equal(await at('installUpdate').textContent(),'Install B66');
    assert.deepEqual(sent,[]);
    await at('installUpdate').click();
    await last('update-install',{version:'66'});
    assert.match(await at('updateState').textContent(),/Keep power connected/);
    await update('restarting');
    assert(await at('checkUpdate').isDisabled());
    assert(!await at('installUpdate').isVisible());
    await update('current',{version:66});
    assert.match(await at('installed').textContent(),/B66/);
    assert.deepEqual(sent,[]);
    assert.deepEqual(errors,[]);
    console.log('PASS',data.model,serial?'UART bridge':'Wi-Fi','form encoding, playback, volume, presets, profile, optical scope and restart, LMS, Wi-Fi, optional Multiroom, PIN scope, manual update and confirmation, mobile width');
  } finally { await page.close(); }
}

(async()=>{
  const browser=await chromium.launch({channel:'chrome',headless:true});
  try {
    for(const serial of [false,true])for(const model of ['Muse Luxe','MnCast','Muse Proto'])await run(browser,serial,model);
  }
  finally { await browser.close(); }
})().catch(err=>{console.error(err);process.exitCode=1;});
