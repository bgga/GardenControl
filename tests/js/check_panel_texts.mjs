// Every code the firmware can send must have a text in the controller panel (web/i18n.js), in Polish and in English:
// a missing one shows the raw key to the user (audit F-6). Usage: node tests/js/check_panel_texts.mjs [repo root]
import { readFileSync } from 'node:fs';
import vm from 'node:vm';

const root = process.argv[2] || '.';
const read = (f) => readFileSync(`${root}/${f}`, 'utf8');
const core = (f) => read(`components/gc_core/src/${f}`);
const ctx = { window: {} };
vm.runInNewContext(read('web/i18n.js'), ctx);
const { pl, en } = ctx.window.GC_I18N;
const problems = [];

// Collects the first group of every match; a pattern that finds (almost) nothing no longer fits the sources.
function codes(what, sources, patterns, atLeast) {
  const found = new Set();
  for (const s of sources) for (const p of patterns) for (const m of s.matchAll(p)) found.add(m[1]);
  if (found.size < atLeast) problems.push(`${what}: only ${found.size} codes found, expected ${atLeast} or more - update this script`);
  return found;
}

const errors = codes('errors', ['common.cpp', 'api.cpp', 'rs485.cpp'].map(core),
  [/error\(\d+, "([a-z0-9_]+)"/g, /fail\(\d+, "([a-z0-9_]+)"/g, /case Err::\w+: return "([a-z0-9_]+)"/g], 40);
errors.delete('ok');
const fields = codes('configuration errors', ['config.cpp', 'sensor_config.cpp', 'json.cpp', 'api.cpp'].map(core),
  [/push_back\(\{[^;]*?, "([a-z0-9_]+)"\}\)/g, /validation_error\(\{\{"[^"]*", "([a-z0-9_]+)"/g], 15);
const alarms = codes('alarms', [...['controller.cpp', 'sensor_monitor.cpp', 'api.cpp'].map(core),
  read('components/gc_platform/net.cpp'), read('components/gc_platform/controller_app.cpp')],
[/raise\("([a-z0-9_]+)"/g, /enter_fault\("([a-z0-9_]+)"/g, /\.code = "([a-z0-9_]+)"/g], 12);
alarms.delete('supervisor_');  // "supervisor_" + code of the output supervisor
for (const c of codes('supervisor', [core('safe_outputs.cpp')], [/code = "([a-z_]+)"/g, /push_back\(\{\w+(?:\.ref)?, "([a-z_]+)"/g], 6))
  if (c !== 'readback_failed' && c !== 'driver_reset') alarms.add('supervisor_' + c);  // these two have alarms of their own
// The status display has short texts of its own for every alarm.
const shown = codes('display alarms', [core('display_screens.cpp')], [/\{"([a-z0-9_]+)", \{"/g], 12);
for (const c of alarms) if (!shown.has(c)) problems.push(`missing display text: ${c}`);
const events = codes('events', [core('events.cpp')], [/case EventType::\w+: return "([a-z0-9_]+)"/g], 12);
// t('some.key') in the panel; keys built from parts end with a dot or an underscore
const used = codes('texts', [read('web/app.js')], [/\bt\('([^']+)'/g,
  /'((?:cfg|fe|fh|fm|od|rs|sens)\.[a-z0-9_.]+)'/g], 200);  // also keys in the tables of the save errors

for (const [prefix, set] of [['err.', errors], ['fe.', fields], ['alarm.', alarms], ['ev.', events], ['', used]])
  for (const c of set) if (!/[._]$/.test(c) && !(prefix + c in pl)) problems.push(`missing text: ${prefix}${c}`);
const vars = (s) => (s.match(/\{\w+\}/g) || []).sort().join();
for (const k of new Set([...Object.keys(pl), ...Object.keys(en)])) {
  if (!(k in pl) || !(k in en)) problems.push(`only in one language: ${k}`);
  else if (vars(pl[k]) !== vars(en[k])) problems.push(`different variables: ${k}`);
}
for (const p of problems) console.error(p);
console.log(`panel texts: ${Object.keys(pl).length} keys, ${errors.size + fields.size + alarms.size + events.size} firmware codes, ${problems.length} problem(s)`);
process.exit(problems.length ? 1 : 0);
