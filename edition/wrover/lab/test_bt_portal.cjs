// Run the actual settings script against synthetic USB and HTTP transports.
const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict');
const template = fs.readFileSync(__dirname+'/../portal/PortalPage.h','utf8');
const program = template.split('<script>')[1].split('</script>')[0];
async function test(usb){
 const entries = {}, sent = [], keys = [];
 for(const [,id] of template.matchAll(/\bid="([^"]+)"/g)) {
   entries[id]={id,options:[{},{}],selectedOptions:[],dataset:{},hidden:false,matches:()=>false,replaceChildren(){},
     closest(){return this.parent??={}}};
 }
 for(const [,bt] of template.matchAll(/data-bt="([^"]+)"/g))keys.push({dataset:{bt}});
 const status={model:'Muse Luxe',audio:{source:'radio',volume:31,preset:0},network:{connected:true},lms:{},presets:[],
   group:{guest_only:true,enabled:true,state:'Idle'},update:{version:67,state:'current'},assist:{mode:2,ready:true,wake:true}};
 const document={getElementById:id=>entries[id],querySelectorAll:()=>keys};
 const context={window:{serialSettingsContext:usb,addEventListener(){}},document,URLSearchParams,setTimeout(){},clearTimeout(){},
    fetch:async(path,opts)=>{
      if(opts.method==='POST') {assert.equal(path,'/config.json');sent.push(Object.fromEntries(opts.body))}
      return {ok:true,json:async()=>status};
    }};
 vm.createContext(context);
 vm.runInContext(program,context);
 await new Promise(setImmediate);
 await vm.runInContext("refresh()",context);
 assert(entries.bt.hidden && entries.btLed.hidden && entries.btHelp.hidden);
 status.bluetooth={state:'Off',connected:false};
 const refresh=async()=>vm.runInContext('refresh()',context);
 await refresh();
 assert(!entries.bt.hidden && !entries.btPair.hidden && entries.btClose.hidden);
 assert(!entries.btLed.hidden && !entries.btHelp.hidden);
 assert.equal(entries.ausb.hidden,!usb);
 assert(entries.astate.textContent.includes('Hey Jarvis'));
 await entries.btPair.onclick();
 Object.assign(status.bluetooth,{state:'Pairing',name:'Muse Luxe-1234'});
 await refresh();
 assert(entries.btState.textContent.includes('Muse Luxe-1234') && entries.btKeys.hidden);
 Object.assign(status.bluetooth,{state:'Connected',connected:true,avrcp:true});
 status.audio={source:'bluetooth',title:'Testing',artist:'Artist',volume:32};
 await refresh();
 assert.equal(entries.now.textContent,'Bluetooth · Artist · Testing');
 assert(entries.scan.hidden && entries.stop.hidden && entries.route.parent.hidden);
 assert(!entries.btKeys.hidden);
 for(const key of keys) await key.onclick();
 await entries.btClose.onclick();
 assert.deepEqual(sent.map(x=>x.command),['pair','prev','play','pause','next','close']);
 assert(sent.every(x=>x.action==='bluetooth'));
 console.log('PASS',usb?'USB':'Wi-Fi','Bluetooth controls, metadata and guest mode');
}
test(false).then(()=>test(true)).catch(e=>{console.error(e);process.exitCode=1});
