import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';
import test from 'node:test';

const source = readFileSync(process.argv[2] ?? 'upstream-site/uvstudio/js/flash.js', 'utf8');
const policyStart = source.indexOf('function applyNavigationCapabilities(');
const policyEnd = source.indexOf('async function detectNavigationCapabilities(', policyStart);
for (const [apps, externalFlash] of [[true, false], [true, true], [false, false], [false, true]]) {
  test(`independent app/raw-flash capability ${apps}/${externalFlash}`, () => {
    const context = {
      navigationCapabilities: null, connectedFirmwareName: 'v2.0.3-l4s',
      firmwareUsesServiceNavigation: () => false,
      appsNavigationItem: {}, externalFlashNavigationItem: {}, factoryResetNavigationItem: {},
      updateNavigationCapability: () => {}, renderFirmwareNavigationTags: () => {},
      window: {dispatchEvent: () => {}}, CustomEvent: class {},
    };
    const script = source.slice(policyStart, policyEnd);
    vm.runInNewContext(script + `\napplyNavigationCapabilities({apps:${apps},externalFlash:${externalFlash}});`, context);
    assert.equal(context.navigationCapabilities.apps, apps);
    assert.equal(context.navigationCapabilities.externalFlash, externalFlash);
  });
}
const start = source.indexOf('async function appDiscoverSlotCount(');
const end = source.indexOf('async function appErase(', start);
assert.ok(start >= 0 && end > start);
const discover = vm.runInNewContext(source.slice(start, end) + '\nappDiscoverSlotCount');
for (const count of [16, 48, 64, 81, 84, 100]) {
  test('discovers ' + count + ' physical slots including empty ones', async () => {
    let calls = 0;
    assert.equal(await discover(async slot => {
      calls++;
      return { status: slot >= count ? 1 : slot % 2 ? 2 : 0 };
    }), count);
    assert.ok(calls <= 8);
  });
}
test('timeout does not invent capacity', async () => {
  await assert.rejects(discover(async () => { throw Error('timeout'); }), /timeout/);
});
test('unknown geometry fails explicitly', async () => {
  await assert.rejects(discover(async () => ({status: 0})), /Unsupported/);
});
test('unexpected status cannot become a valid slot', async () => {
  await assert.rejects(discover(async slot => ({status: slot === 100 ? 1 : 6})), /Unexpected/);
});

const packagePath=(process.argv[2]??'upstream-site/uvstudio/js/flash.js').replace(/flash\.js$/,'firmware-package.js');
const sandbox={Uint8Array,DataView};
vm.runInNewContext(readFileSync(packagePath,'utf8'),sandbox);
const fw=sandbox.UVStudioFirmwarePackage;
for(const size of [0x4000,0x4001,0x5000,0x5001,0x6000,0x6001]){
  test('firmware pack boundary '+size,()=>{
    const pack=new Uint8Array(size);
    const view=new DataView(pack.buffer);
    view.setUint32(0,0x31415746,true);
    view.setUint16(4,1,true);
    view.setUint16(6,32,true);
    view.setUint32(8,size-32,true);
    view.setUint32(12,fw.crc32(pack.subarray(32)),true);
    if(size>0x6000)assert.throws(()=>fw.parseAssetPack(pack),/larger/);
    else assert.equal(fw.parseAssetPack(pack).payloadSize,size-32);
  });
}
const infoStart=source.indexOf('async function assetInfo(');
const infoEnd=source.indexOf('async function assetErase(',infoStart);
for(const [length,capacity] of [[52,16384],[53,20480],[53,24576]]){
  test('asset INFO negotiation '+length+' bytes',async()=>{
    const data=new Uint8Array(length);
    if(length===53)data[52]=capacity/1024;
    const info=vm.runInNewContext(source.slice(infoStart,infoEnd)+'\nassetInfo',{
      Uint8Array,MSG_ASSET_INFO:0x0750,MSG_ASSET_INFO_RESP:0x0751,
      window:{UVStudioFirmwarePackage:fw},slotCommand:async()=>data
    });
    assert.equal((await info(0)).capacity,capacity);
  });
}
