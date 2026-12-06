// Source-level regression check only: does not compile or execute firmware.
// Run from the repository root: node tools/check-menu-settings.mjs
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {execFileSync} from 'node:child_process';

const baseline = '36991fd920f02bd0bd3c681624498d34944a8c8d';
const original = execFileSync('git', ['show', `${baseline}:App/app/menu.c`], {encoding: 'utf8'});
const oldDefs = execFileSync('git', ['show', `${baseline}:App/app/menu_settings.def`], {encoding: 'utf8'});
const current = readFileSync('App/app/menu.c', 'utf8');
const definitions = readFileSync('App/app/menu_settings.def', 'utf8');
const presets = JSON.parse(readFileSync('CMakePresets.json', 'utf8')).configurePresets;
function preset(name) {
    const p = presets.find(p => p.name === name);
    assert(p, `Missing preset ${name}`);
    const parents = p.inherits ? [p.inherits].flat() : [];
    return Object.assign({}, ...parents.map(preset), p.cacheVariables);
}
let flags;
const strip = text => text.replace(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\/\*[\s\S]*?\*\/|\/\/[^\n]*/g,
    token => token.startsWith('/') ? '' : token);
const compact = text => strip(text).replace(/\s+/g, '');

// Evaluate feature guards, not C code. Unsupported expressions fail closed.
function condition(expression) {
    const value = expression.replace(/defined\s*\(?\s*(\w+)\s*\)?/g,
        (_, name) => flags[name] === true ? '1' : '0')
        .replace(/\b[A-Za-z_]\w*\b/g, name => flags[name] === true ? '1' : '0');
    assert(/^[\d\s!&|()=<>+*-]+$/.test(value), `Unsupported guard: ${expression}`);
    return Boolean(Function(`return (${value});`)());
}
function enabled(text) {
    const stack = [];
    let active = true;
    const output = [];
    for (const line of strip(text).split('\n')) {
        const directive = /^\s*#(ifdef|ifndef|if|elif|else|endif)\b\s*(.*)/.exec(line);
        if (!directive) { if (active) output.push(line); continue; }
        const [, kind, expression] = directive;
        if (kind === 'if' || kind === 'ifdef' || kind === 'ifndef') {
            const test = kind === 'if' ? condition(expression) :
                (flags[expression.trim()] === true) !== (kind === 'ifndef');
            stack.push({parent: active, taken: test});
            active = active && test;
        } else {
            const frame = stack.at(-1);
            assert(frame, 'Unbalanced feature guards');
            if (kind === 'endif') { active = frame.parent; stack.pop(); }
            else {
                const test = kind === 'else' || condition(expression);
                active = frame.parent && !frame.taken && test;
                frame.taken ||= test;
            }
        }
    }
    assert.equal(stack.length, 0, 'Unclosed feature guard');
    return output.join('\n');
}
function section(text, from, to) {
    const start = text.indexOf(from);
    const end = text.indexOf(to, start + from.length);
    assert(start >= 0 && end > start, `Missing section ${from}: start=${start}, end=${end}`);
    return text.slice(start, end);
}
function cases(text) {
    const result = new Map();
    const start = text.indexOf('{', text.indexOf('switch'));
    assert(start >= 0, 'Missing switch');
    let depth = 1;
    const labels = [];
    // Skip string/character literals and nested switch labels.
    const tokens = /"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[{}]|case\s+MENU_\w+\s*:|default\s*:/g;
    tokens.lastIndex = start + 1;
    let token, end = text.length;
    while ((token = tokens.exec(text))) {
        if (token[0] === '{') depth++;
        else if (token[0] === '}') {
            if (--depth === 0) { end = token.index; break; }
        } else if (depth === 1 && /^(?:case|default)\b/.test(token[0])) {
            labels.push({ index: token.index, length: token[0].length,
                id: /^case\s+(MENU_\w+)/.exec(token[0])?.[1] });
        }
    }
    assert.equal(depth, 0, 'Unclosed switch');
    for (let i = 0; i < labels.length; i++) {
        if (!labels[i].id) continue;
        let j = i, body;
        do {
            body = text.slice(labels[j].index + labels[j].length,
                j + 1 < labels.length ? labels[j + 1].index : end);
            j++;
        } while (!body.trim() && j < labels.length);
        result.set(labels[i].id, body.trim());
    }
    return result;
}
const ranges = [
    ['int MENU_GetLimits', 'void MENU_AcceptSetting'],
    ['void MENU_AcceptSetting', 'static void MENU_ClampSelection'],
    ['void MENU_ShowCurrentSetting', 'static KEY_Code_t edit_last_key']
];

let count = 0;
for (const name of ['Custom','Fusion','Service','Transfer','FieldOps','Labs','Max','L4S','L4S8K']) {
    flags = preset(name);
    flags.ENABLE_CW_MODULATOR = flags.ENABLE_FEAT_NR7Y_CW === true;
    flags.ENABLE_FMRADIO_EMBEDDED = flags.ENABLE_FMRADIO && !flags.ENABLE_FEAT_F4HWN_OVERLAY_APPS;
    const before = ranges.map(([a,b]) => cases(section(enabled(original), a, b)));
    const after = ranges.map(([a,b]) => cases(section(enabled(current), a, b)));
    const oldEntries = new Set([...enabled(oldDefs).matchAll(/^MENU_SETTING\((MENU_\w+),\s*([^,]+),\s*([^,]+),\s*(.+)\)$/gm)].map(e=>compact(e[0])));
    const entries = [...enabled(definitions).matchAll(/^MENU_(SETTING|VFO_SETTING)\((MENU_\w+),\s*([^,]+),\s*([^,]+),\s*(.+)\)$/gm)];
    const migrated = new Set();
    for (const [line, scope, id, field, minimum, maximum] of entries) {
        if (oldEntries.delete(compact(line))) continue;
        assert(!migrated.has(id), name + ': duplicate ' + id);
        migrated.add(id);
        const limits = before[0].get(id);
        assert(limits, name + ': missing limits ' + id);
        const min = /\*pMin\s*=\s*([^;]+);/.exec(limits)?.[1] ?? '0';
        const max = /\*pMax\s*=\s*([^;]+);/.exec(limits)?.[1];
        assert.equal(compact(minimum), compact(min), id + ': minimum');
        assert.equal(compact(maximum), compact(max), id + ': maximum');
        const value = scope === 'VFO_SETTING' ? 'gTxVfo->' + field : field;
        const write = scope === 'VFO_SETTING'
            ? value + ' = gSubMenuSelection; gRequestSaveChannel = 1; return;'
            : value + ' = gSubMenuSelection; break;';
        assert.equal(compact(before[1].get(id)), compact(write), id + ': side effects');
        assert.equal(compact(before[2].get(id)), compact('gSubMenuSelection = ' + value + '; break;'), id + ': read');
        for (const map of after) assert(!map.has(id), id + ': stale switch case');
        count++;
    }
    assert.equal(oldEntries.size, 0, name + ': existing descriptor removed');
    for (let i = 0; i < before.length; i++) {
        for (const [id, body] of before[i]) {
            if (migrated.has(id)) continue;
            assert(after[i].has(id), name + ': special case removed ' + id);
            let expected = compact(body);
            // Native CW recording was intentionally replaced by the text editor.
            // Continue comparing the entire existing play/repeat path byte for byte.
            if (i === 1 && /^MENU_CW_MSG[1-4]$/.test(id)) {
                const recording = compact(`if(gSubMenuSelection == 1) {
                    if(gTxVfo->Modulation != MODULATION_CW) {
                        gCwNoKeyerError = true;
                        gRequestDisplayScreen = DISPLAY_MENU;
                        return;
                    }
                    gCwNoKeyerError = false;
                    CW_StartRecording(macroIdx);
                    edit_index = 0;
                } else `);
                assert(expected.includes(recording), name + ': original CW recording branch missing');
                expected = expected.replace(recording, '');
            }
            assert.equal(compact(after[i].get(id)), expected, name + ': special behavior changed ' + id);
        }
    }
}
assert(compact(current).includes(compact('if (setting->vfo) gRequestSaveChannel = 1; else gRequestSaveSettings = true;')));
assert(compact(current).includes(compact('*MENU_SettingAddress(setting) = (unsigned char)gSubMenuSelection;')));
assert(compact(current).includes(compact('gSubMenuSelection = *MENU_SettingAddress(setting);')));
console.log('PASS: ' + count + ' preset-specific new descriptors and unchanged special cases.');
