import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';
import test from 'node:test';

const source = readFileSync(process.argv[2] ?? 'upstream-site/uvstudio/js/flash.js', 'utf8');
const start = source.indexOf('async function appDiscoverSlotCount(');
const end = source.indexOf('async function appErase(', start);
assert.ok(start >= 0 && end > start);
const discover = vm.runInNewContext(source.slice(start, end) + '\nappDiscoverSlotCount');
for (const count of [16, 48, 64, 100]) {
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
