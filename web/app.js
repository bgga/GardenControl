'use strict';
// GardenControl web UI. Plain DOM, no external dependencies. All dynamic text goes through
// textContent (never innerHTML) to prevent XSS. Token lives in sessionStorage (no cookies => no CSRF).
// Look (app.css): the colours, shapes and icons of GardenControl Server, without its framework, font or charts.
// Icon outlines: Lucide, (c) 2026 Lucide Icons and Contributors (ISC); clock, stop and square come from Feather,
// (c) Cole Bemis (MIT). Full texts: third_party/lucide/LICENSE and THIRD_PARTY_NOTICES.md of a release.
(function () {
  const I18N = window.GC_I18N || { pl: {} };
  const S = {
    token: sessionStorage.getItem('gc_token') || '',
    lang: localStorage.getItem('gc_lang') || 'pl',
    info: null, status: null, statusAt: 0, tab: 'dash', online: true,
    cfg: null, cfgRev: 0, inventory: null, secrets: null, edit: null, dirty: false, cfgErrors: null,
    sub: { config: 'general', system: 'general' },  // current subpage of each split tab
    events: [], lastSeq: 0, histLoaded: false, updaters: [], timer: null, histTimer: null, zoneDur: {},
  };

  // ---------------------------------------------------------------- helpers
  function t(key, vars) {
    let s = (I18N[S.lang] && I18N[S.lang][key]) || (I18N.pl && I18N.pl[key]) || key;
    if (vars) for (const k of Object.keys(vars)) s = s.replace('{' + k + '}', String(vars[k]));
    return s;
  }
  function h(tag, attrs, ...kids) {
    const el = document.createElement(tag);
    if (attrs) {
      for (const k of Object.keys(attrs)) {
        const v = attrs[k];
        if (v === null || v === undefined || v === false) continue;
        if (k === 'class') el.className = v;
        else if (k === 'text') el.textContent = v;
        else if (k.startsWith('on') && typeof v === 'function') el.addEventListener(k.slice(2), v);
        else if (k === 'value') el.value = v;
        else if (k === 'checked') el.checked = !!v;
        else el.setAttribute(k, v === true ? '' : String(v));
      }
    }
    for (const kid of kids.flat()) {
      if (kid === null || kid === undefined || kid === false) continue;
      el.append(kid instanceof Node ? kid : document.createTextNode(String(kid)));
    }
    return el;
  }
  const $ = (id) => document.getElementById(id);
  const ICONS = {
    dash: 'M12 14l4-4M3.34 19a10 10 0 1 1 17.32 0',
    zones: 'M14 9.536V7a4 4 0 0 1 4-4h1.5a.5.5 0 0 1 .5.5V5a4 4 0 0 1-4 4 4 4 0 0 0-4 4c0 2 1 3 1 5a5 5 0 0 1-1 3M4 9a5 5 0 0 1 8 4 5 5 0 0 1-8-4M5 21h14',
    programs: 'M16 2v3M17 15.5v1.7l1 .625M21 8.936V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h3.935M3 9h9.873M8 2v3M12 17a5 5 0 1 0 10 0a5 5 0 1 0 -10 0',
    history: 'M3 12a9 9 0 1 0 9-9 9.75 9.75 0 0 0-6.74 2.74L3 8M3 3v5h5M12 7v5l4 2',
    rs485: 'M17 19a1 1 0 0 1-1-1v-2a2 2 0 0 1 2-2h2a2 2 0 0 1 2 2v2a1 1 0 0 1-1 1zM17 21v-2M19 14V6.5a1 1 0 0 0-7 0v11a1 1 0 0 1-7 0V10M21 21v-2M3 5V3M4 10a2 2 0 0 1-2-2V6a1 1 0 0 1 1-1h4a1 1 0 0 1 1 1v2a2 2 0 0 1-2 2zM7 5V3',
    config: 'M10 5H3M12 19H3M14 3v4M16 17v4M21 12h-9M21 19h-5M21 5h-7M8 10v4M8 12H3',
    system: 'M9.671 4.136a2.34 2.34 0 0 1 4.659 0 2.34 2.34 0 0 0 3.319 1.915 2.34 2.34 0 0 1 2.33 4.033 2.34 2.34 0 0 0 0 3.831 2.34 2.34 0 0 1-2.33 4.033 2.34 2.34 0 0 0-3.319 1.915 2.34 2.34 0 0 1-4.659 0 2.34 2.34 0 0 0-3.32-1.915 2.34 2.34 0 0 1-2.33-4.033 2.34 2.34 0 0 0 0-3.831A2.34 2.34 0 0 1 6.35 6.051a2.34 2.34 0 0 0 3.319-1.915M9 12a3 3 0 1 0 6 0a3 3 0 1 0 -6 0',
    logo: 'M7 16.3c2.2 0 4-1.83 4-4.05 0-1.16-.57-2.26-1.71-3.19S7.29 6.75 7 5.3c-.29 1.45-1.14 2.84-2.29 3.76S3 11.1 3 12.25c0 2.22 1.8 4.05 4 4.05M12.56 6.6A11 11 0 0 0 14 3.02c.5 2.5 2 4.9 4 6.5s3 3.5 3 5.5a6.98 6.98 0 0 1-11.91 4.97',
    stop: 'M2.586 16.726A2 2 0 0 1 2 15.312V8.688a2 2 0 0 1 .586-1.414l4.688-4.688A2 2 0 0 1 8.688 2h6.624a2 2 0 0 1 1.414.586l4.688 4.688A2 2 0 0 1 22 8.688v6.624a2 2 0 0 1-.586 1.414l-4.688 4.688a2 2 0 0 1-1.414.586H8.688a2 2 0 0 1-1.414-.586z',
    play: 'M5 5a2 2 0 0 1 3.008-1.728l11.997 6.998a2 2 0 0 1 .003 3.458l-12 7A2 2 0 0 1 5 19z',
    square: 'M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2z',
    clock: 'M2 12a10 10 0 1 0 20 0a10 10 0 1 0 -20 0M12 6v6l4 2',
    days: 'M8 2v3M16 2v3M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2zM3 9h18M8 13h.01M12 13h.01M16 13h.01M8 17h.01M12 17h.01M16 17h.01',
    timer: 'M10 2L14 2M12 14L15 11M4 14a8 8 0 1 0 16 0a8 8 0 1 0 -16 0',
    repeat: 'M2 9l3-3 3 3M13 18H7a2 2 0 0 1-2-2V6M22 15l-3 3-3-3M11 6h6a2 2 0 0 1 2 2v10',
  };
  // Decorative: every icon stands next to its text.
  function ico(name) {
    const NS = 'http://www.w3.org/2000/svg';
    const svg = document.createElementNS(NS, 'svg'), path = document.createElementNS(NS, 'path');
    svg.setAttribute('viewBox', '0 0 24 24');
    svg.setAttribute('class', 'ico');
    svg.setAttribute('aria-hidden', 'true');
    path.setAttribute('d', ICONS[name]);
    svg.append(path);
    return svg;
  }
  const fact = (icon, ...kids) => h('div', { class: 'fact' }, ico(icon), h('div', null, kids));
  function clear(el) { while (el.firstChild) el.removeChild(el.firstChild); return el; }
  function reqId() {
    const b = new Uint8Array(12);
    crypto.getRandomValues(b);  // works in insecure (plain HTTP LAN) contexts, unlike randomUUID
    return Array.from(b, (x) => x.toString(16).padStart(2, '0')).join('');
  }
  function fmtDur(sec) {
    sec = Math.max(0, Math.round(sec));
    const hh = Math.floor(sec / 3600), mm = Math.floor((sec % 3600) / 60), ss = sec % 60;
    const p = (n) => String(n).padStart(2, '0');
    return hh ? hh + ':' + p(mm) + ':' + p(ss) : mm + ':' + p(ss);
  }
  // Planned time in words, as in GardenControl Server: "10 min", "1 min 40 s". fmtDur() stays for countdowns.
  function fmtWords(sec) {
    sec = Math.max(0, Math.round(sec));
    return [[Math.floor(sec / 3600), 'h'], [Math.floor((sec % 3600) / 60), 'min'], [sec % 60, 's']]
      .filter(([n]) => n).map(([n, u]) => n + ' ' + u).join(' ') || '0 s';
  }
  const fmtNum = (v, d) => v.toLocaleString(S.lang === 'en' ? 'en-GB' : 'pl-PL', { minimumFractionDigits: d, maximumFractionDigits: d });
  // Analog sensors (ADR-054, ADR-057): the measured value, or why there is none. "+ 0" turns a rounded -0 into 0.
  const fmtValue = (v, unit, decimals) => fmtNum(Number(v.toFixed(decimals)) + 0, decimals) + ' ' + unit;
  const clone = (x) => JSON.parse(JSON.stringify(x));
  // A saturated input proves only "at least that much" (at most, on a descending scale).
  function sensorValue(s) {
    if (s.value === undefined) return '—';
    const c = s.quality === 'limit' && S.cfg && (S.cfg.sensors || []).find((x) => x.id === s.id);
    return (c ? (c.value_20ma < c.value_4ma ? '≤ ' : '≥ ') : '') + fmtValue(s.value, s.unit, s.decimals);
  }
  // Flow meter (ADR-063). Without pulses the reading is 0, but a disconnected sensor looks the same: the state says so.
  const flowRate = (f) => (f.lpm === undefined ? '—' : fmtNum(f.lpm, 1) + ' l/min');
  const fmtLitres = (l) => (l >= 10000 ? fmtNum(l / 1000, 2) + ' m³' : fmtNum(l, 1) + ' l');
  const sensorDot = (s) => ({ ok: 'ok', waiting: '', off: '', saturated: 'warn' }[s.state] ?? 'bad');
  const sensorCurrent = (s) => (s.current_ua === undefined ? '' : fmtNum(s.current_ua / 1000, 2) + ' mA');
  const sensorAge = (s) => (s.age_ms === undefined ? '' : t('sens.age', { s: fmtWords(Math.max(1, s.age_ms / 1000)) }));
  // The scale in presentation units, whatever its notation in the configuration: pressure in millibars, the rest as is.
  const scaleOf = (s) => (s.type === 'pressure' ? { v4: 'min_mbar', v20: 'max_mbar', offset: 'offset_mbar', per: 1000 }
    : { v4: 'value_4ma', v20: 'value_20ma', offset: 'offset', per: 1 });
  const sensorUnit = (s) => { const p = S.sensorTypes.find((x) => x.type === s.type); return (p && p.unit) || s.unit || ''; };
  // Mirrors scale_current() in the firmware: the result of the form before it is saved. null = the scale is incomplete.
  function previewValue(s, ua) {
    const k = scaleOf(s), [v4, v20, off] = [s[k.v4], s[k.v20], s[k.offset] || 0];
    if (v4 == null || v20 == null || v4 === v20) return null;
    const v = v4 + (Math.min(ua, 20000) - 4000) * (v20 - v4) / 16000 + off;
    return (s.type === 'pressure' ? Math.max(v, v4) : v) / k.per;
  }
  // The time zone of the controller, or undefined (= the zone of the browser) when Intl does not know its name: the
  // name is free text in the configuration, the controller itself only uses the POSIX rule.
  let tzKnown = { name: '', ok: false };
  function tzName() {
    const name = (S.status && S.status.time && S.status.time.tz) || '';
    if (name !== tzKnown.name) {
      let ok = true;
      try { new Intl.DateTimeFormat('en-GB', { timeZone: name }); } catch (e) { ok = false; }
      tzKnown = { name, ok };
    }
    return tzKnown.ok ? name : undefined;
  }
  let fmtCache = { key: '', f: null };  // Intl.DateTimeFormat construction is expensive (history rows)
  function fmtTime(utc) {
    if (!utc) return '—';
    const d = new Date(utc * 1000);
    try {
      const key = S.lang + '|' + (tzName() || '');
      if (fmtCache.key !== key) {
        fmtCache = { key, f: new Intl.DateTimeFormat(S.lang === 'en' ? 'en-GB' : 'pl-PL', {
          timeZone: tzName(), weekday: 'short', day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit',
        }) };
      }
      return fmtCache.f.format(d);
    } catch (e) { return d.toLocaleString(); }
  }
  function fmtDate(utc) {
    if (!utc) return '—';
    try {
      return new Intl.DateTimeFormat(S.lang === 'en' ? 'en-GB' : 'pl-PL', { timeZone: tzName(), dateStyle: 'medium' }).format(new Date(utc * 1000));
    } catch (e) { return new Date(utc * 1000).toLocaleDateString(); }
  }
  // Local date on the controller (its time zone, its clock when it is known).
  function localDate() {
    const ms = S.status && S.status.time && S.status.time.valid ? S.status.time.utc * 1000 : Date.now();
    const parts = {};
    for (const p of new Intl.DateTimeFormat('en-GB', { timeZone: tzName(), year: 'numeric', month: '2-digit', day: '2-digit' }).formatToParts(new Date(ms))) parts[p.type] = p.value;
    return parts;
  }
  const monthDay = (md) => Number(md.slice(3)) + ' ' + t('months').split(',')[Number(md.slice(0, 2)) - 1];
  // Watering days of a program in words, e.g. "co 3 dni od 17.12.2026 · 1 maj – 30 wrz" (ADR-047).
  function dayRuleText(p) {
    const days = t('days').split(',');
    const rule = p.day_rule === 'interval' ? t('prog.every', { n: p.interval_days, d: p.interval_start.split('-').reverse().join('.') })
      : p.day_rule === 'odd' || p.day_rule === 'even' ? t('rule.' + p.day_rule) : p.weekdays.map((d) => days[d - 1]).join(' ');
    return rule + (p.season_from && p.season_to ? ' · ' + monthDay(p.season_from) + ' – ' + monthDay(p.season_to) : '');
  }
  // The same for the program card: plain weekdays as seven marks, any other rule in words.
  function dayMarks(p) {
    if ((p.day_rule && p.day_rule !== 'weekdays') || p.season_from) return dayRuleText(p);
    return h('div', { class: 'days view', role: 'img', 'aria-label': dayRuleText(p) },
      t('days').split(',').map((d, i) => h('span', { class: p.weekdays.includes(i + 1) ? 'on' : null, text: d })));
  }
  // Seconds a step waters if the program starts today: mirrors adjusted_step_seconds() in the firmware (ADR-048).
  function adjustedSeconds(c, step) {
    const z = c.zones.find((x) => x.id === step.zone_id);
    if (!z || !z.enabled) return 0;
    const m = c.adjust_monthly && c.adjust_monthly.enabled ? c.adjust_monthly.pct[Number(localDate().month) - 1] : 100;
    const pct = (v) => (v == null ? 100 : v);
    return Math.min(z.max_s, Math.floor((step.duration_s * pct(c.adjust_pct) * pct(z.adjust_pct) * m + 500000) / 1000000));
  }
  // The panel is served over plain HTTP, where browsers offer no navigator.clipboard: select a hidden field instead.
  async function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) {
      try { await navigator.clipboard.writeText(text); return true; } catch (e) { /* fall through */ }
    }
    const ta = h('textarea', { readonly: true, 'aria-hidden': 'true', class: 'offscreen' });
    ta.value = text;
    document.body.append(ta);
    ta.select();
    ta.setSelectionRange(0, text.length);  // iOS
    let ok = false;
    try { ok = document.execCommand('copy'); } catch (e) { ok = false; }
    ta.remove();
    return ok;
  }
  let toastTimer = null;
  function toast(msg, bad) {
    const el = $('toast');
    el.textContent = msg;
    el.className = 'toast' + (bad ? ' bad' : '');
    el.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { el.hidden = true; }, bad ? 6000 : 3500);
  }
  function errText(res) {
    const code = (res.data && res.data.error) || (res.status === 0 ? 'network' : 'internal');
    return t('err.' + code);
  }

  async function api(method, path, body) {
    const opts = { method, headers: {}, cache: 'no-store' };
    if (S.token) opts.headers.Authorization = 'Bearer ' + S.token;
    if (body !== undefined) { opts.headers['Content-Type'] = 'application/json'; opts.body = JSON.stringify(body); }
    let res;
    try { res = await fetch('/api/v1/' + path, opts); } catch (e) { return { ok: false, status: 0, data: { error: 'network' } }; }
    let data = {};
    try { data = await res.json(); } catch (e) { data = {}; }
    if (res.status === 401 && !path.startsWith('auth/')) { setToken(''); render(); }
    return { ok: res.ok, status: res.status, data, retryAfter: res.headers.get('Retry-After') };
  }
  function setToken(tok) {
    S.token = tok;
    if (tok) sessionStorage.setItem('gc_token', tok); else sessionStorage.removeItem('gc_token');
  }

  // ---------------------------------------------------------------- header / polling
  function header() {
    const info = S.info, st = S.status;
    document.documentElement.lang = S.lang;
    document.body.classList.toggle('in', !!S.token);  // side menu and bottom bar only after signing in
    $('device-name').textContent = (S.token && S.cfg && S.cfg.device_name) || t('app.controller');
    const sim = $('sim-banner');
    sim.hidden = !(info && info.device && info.device.simulated);
    if (!sim.hidden) { clear(sim).append(h('span', { text: t('sim.banner') })); }
    const hw = $('hw-badge');
    const hws = info && info.device && info.device.hw_status;
    hw.hidden = !hws;
    if (hws) {
      const rep = info.device.hil_report;
      hw.textContent = t('hw.' + hws) + (hws === 'HIL_VALIDATED' && rep ? ' (HIL ' + rep + ')' : '');
      hw.className = 'badge ' + (hws === 'HIL_VALIDATED' ? 'ok' : hws === 'BENCH_TEST' ? 'bad' : 'warn');
    }
    const mb = $('mode-badge');
    mb.hidden = !st;
    if (st) {
      mb.textContent = t('mode.' + st.mode);
      mb.className = 'badge ' + ({ fault: 'bad', auto: 'ok', disarmed: '' }[st.mode] ?? 'info');
    }
    $('stop-all').hidden = !S.token;
    clear($('stop-all')).append(ico('stop'), t('stop'));
    $('conn').hidden = S.online || !S.token;
    $('conn').textContent = t('conn.lost');
  }

  async function poll() {
    if (!S.token || document.hidden) return;
    const r = await api('GET', 'status');
    if (r.ok) {
      S.online = true;
      S.status = r.data;
      S.statusAt = Date.now();
      if (!S.cfg) {  // the request at start failed: try again until the views have something to show
        if (await loadConfig()) { render(); return; }
      } else if (r.data.revision !== S.cfgRev && !S.dirty) {
        await loadConfig();
        // Changed elsewhere (server, another browser): an untouched editor copy would overwrite it on the next save.
        if (S.edit && !S.dirty) { S.edit = null; if (EDIT_TABS.includes(S.tab)) { render(); return; } }
      }
      for (const u of S.updaters) u();
    } else if (r.status === 0 || r.status >= 500) {
      S.online = false;
    }
    header();
  }
  // One request at a time (the device serves HTTP from a single task): every 1 s while watering,
  // every 3 s otherwise; the countdown runs locally in between.
  function startPolling() {
    clearTimeout(S.timer);
    const gen = S.pollGen = (S.pollGen || 0) + 1;
    const loop = async () => {
      if (gen !== S.pollGen) return;
      await poll();
      if (gen !== S.pollGen) return;
      const busy = S.status && ((S.status.phase && S.status.phase !== 'idle' && S.status.phase !== 'soak') || (S.status.flow && S.status.flow.state === 'flowing'));
      S.timer = setTimeout(loop, busy ? 1000 : 3000);
    };
    loop();
  }
  async function loadConfig() {
    const r = await api('GET', 'config');
    if (!r.ok) return false;
    S.cfg = r.data.config;
    S.cfgRev = r.data.revision;
    S.inventory = r.data.inventory;
    S.secrets = r.data.secrets;
    S.limits = r.data.hard_limits;
    S.sensorTypes = r.data.sensor_types;
    return true;
  }

  // ---------------------------------------------------------------- auth views
  function viewLogin(main) {
    const info = S.info || {};
    if (!info.password_set) {
      const code = h('input', { type: 'text', autocomplete: 'off', autocapitalize: 'characters', maxlength: 16 });
      const p1 = h('input', { type: 'password', autocomplete: 'new-password', maxlength: 64 });
      const p2 = h('input', { type: 'password', autocomplete: 'new-password', maxlength: 64 });
      const msg = h('p', { class: 'muted' });
      const form = h('form', { class: 'card login', onsubmit: async (e) => {
        e.preventDefault();
        if (p1.value !== p2.value) { msg.textContent = t('setup.mismatch'); return; }
        const r = await api('POST', 'auth/setup', { code: code.value, password: p1.value });
        if (r.ok) { setToken(r.data.token); await boot(); } else { msg.textContent = errText(r); }
      } },
      h('h2', { text: t('setup.title') }), h('p', { class: 'muted small', text: t('setup.help') }),
      info.setup_active ? null : h('p', { class: 'errors', text: t('setup.closed') }),
      h('label', { class: 'f' }, t('setup.code'), code), h('label', { class: 'f' }, t('login.password'), p1),
      h('label', { class: 'f' }, t('setup.password2'), p2),
      h('div', { class: 'row' }, h('button', { class: 'btn primary', type: 'submit', text: t('setup.submit') })), msg);
      main.append(form);
      return;
    }
    const pw = h('input', { type: 'password', autocomplete: 'current-password', maxlength: 256 });
    const msg = h('p', { class: 'muted' });
    main.append(h('form', { class: 'card login', onsubmit: async (e) => {
      e.preventDefault();
      const r = await api('POST', 'auth/login', { password: pw.value });
      pw.value = '';
      if (r.ok) { setToken(r.data.token); await boot(); }
      else if (r.status === 429) msg.textContent = t('login.retry', { s: r.retryAfter || '?' });
      else msg.textContent = errText(r);
    } }, h('h2', { text: t('login.title') }), h('label', { class: 'f' }, t('login.password'), pw),
    h('div', { class: 'row' }, h('button', { class: 'btn primary', type: 'submit', text: t('login.submit') })), msg));
    pw.focus();
  }

  // ---------------------------------------------------------------- commands
  async function cmd(method, path, body, okMsg) {
    const r = await api(method, path, body);
    if (r.ok) { if (okMsg) toast(okMsg); }
    else toast(errText(r), true);
    poll();
    return r;
  }
  async function stopAll() {
    const r = await api('POST', 'stop');
    if (r.ok) toast(t('stop.done', { ms: r.data.latency_ms }));
    else toast(errText(r), true);
    poll();
  }

  // ---------------------------------------------------------------- dashboard
  function remainingNow() {
    const st = S.status;
    if (!st || !st.current) return 0;
    const el = (Date.now() - S.statusAt) / 1000;
    return st.phase === 'watering' ? Math.max(0, st.current.remaining_s - el) : st.current.remaining_s;
  }
  // Cycle & Soak (ADR-042): time until the next cycle may start while the run soaks.
  function soakLeft() {
    const st = S.status;
    if (!st || st.current || st.phase !== 'soak') return 0;
    return Math.max(0, st.phase_remaining_s - (Date.now() - S.statusAt) / 1000);
  }
  // "Zone 1 (cycle 2/3)", "Zone 1 (test)"
  function itemLabel(it) {
    const name = it.zone_name || ('#' + it.zone_id);
    if (it.cycles > 1) return name + ' (' + t('dash.cycle', { c: it.cycle, n: it.cycles }) + ')';
    return it.test ? name + ' (' + t('dash.test_item') + ')' : name;
  }
  function viewDash(main) {
    // State card
    const stBody = h('div');
    const stateCard = h('section', { class: 'card' }, h('h2', { text: t('dash.state') }), stBody);
    let stVersion = null, remEl = null, barEl = null, rainEl = null;
    // Rain during a scheduled run (ADR-053): time until the run is ended, unless the rain stops.
    const rainText = (r) => (!r.active ? t('dash.rain_off') : r.interrupt_in_s === undefined ? t('dash.rain_on')
      : t('dash.rain_interrupt', { s: r.interrupt_in_s }));
    // Countdown between polls: text and bar only, buttons stay in place (no lost taps).
    const tickState = () => {
      if (rainEl && S.status && S.status.rain) rainEl.textContent = rainText(S.status.rain);
      if (remEl && S.status && S.status.phase === 'soak' && !S.status.current) { remEl.textContent = fmtDur(soakLeft()); return; }
      const z = S.status && S.status.current;
      if (!z || !remEl) return;
      const rem = remainingNow();
      remEl.textContent = fmtDur(rem);
      barEl.style.width = (z.duration_s ? Math.min(100, 100 * (1 - rem / z.duration_s)) : 0).toFixed(1) + '%';
    };
    const upState = () => {
      const st = S.status;
      // The LED and the buzzer change after the snapshot they follow (own task), so its version does not cover them.
      const sv = st && st.signals ? [st.signals.led, st.signals.color, st.signals.buzzer, st.signals.quiet].join() : '';
      const ver = st ? st.version + '|' + st.time.valid + '|' + sv : null;
      if (ver !== null && ver === stVersion) { tickState(); return; }
      stVersion = ver;
      remEl = barEl = rainEl = null;
      clear(stBody);
      if (!st) return;
      const watering = !!st.current && st.phase === 'watering';
      stateCard.className = 'card' + (watering ? ' live' : '');
      const now = h('div', { class: 'now' + (watering ? ' water' : '') });
      const tag = (cls, text) => h('span', { class: 'tag' }, h('span', { class: 'dot ' + cls, 'aria-hidden': 'true' }), text);
      if (st.mode === 'disarmed') stBody.append(h('p', { class: 'muted', text: t('dash.disarmed_info') }));
      if (st.mode === 'fault') stBody.append(h('p', { class: 'errors', text: t('dash.fault_info') }));
      if (st.current) {
        const z = st.current;
        const rem = remainingNow();
        const pct = z.duration_s ? Math.min(100, 100 * (1 - rem / z.duration_s)) : 0;
        const bar = h('div');
        bar.style.width = pct.toFixed(1) + '%';
        barEl = bar;
        remEl = h('div', { class: 'big', text: fmtDur(rem) });
        now.append(tag(watering ? 'water' : '', t('phase.' + st.phase)), h('div', null, h('strong', { text: itemLabel(z) })),
          remEl, h('div', { class: 'progress' }, bar));
        stBody.append(now, h('div', { class: 'row' }, h('button', { class: 'btn', onclick: () =>
          cmd('POST', 'zones/' + z.zone_id + '/stop', {}) }, ico('square'), t('zone.stop'))));
      } else if (st.phase === 'soak') {
        remEl = h('div', { class: 'big', text: fmtDur(soakLeft()) });
        now.append(tag('info', t('phase.soak')), h('div', null, h('strong', { text: t('dash.soak_wait') })), remEl);
        stBody.append(now);
      } else {
        now.append(tag(st.mode === 'fault' ? 'bad' : '', t('dash.idle')));
        stBody.append(now);
      }
      if (st.queue && st.queue.length) {
        stBody.append(h('h3', { text: t('dash.queue') }), h('ol', { class: 'small' }, st.queue.map((q) =>
          h('li', { text: itemLabel(q) + ' — ' + fmtWords(q.duration_s) }))));
      }
      const dl = h('dl', { class: 'kv' });
      dl.append(h('dt', { text: t('dash.time') }), h('dd', { text: st.time.valid ? fmtTime(st.time.utc) : t('dash.time_invalid') }));
      if (st.rain && st.rain.configured) dl.append(h('dt', { text: t('dash.rain') }), rainEl = h('dd', { text: rainText(st.rain) }));
      const bt = st.boot || {};  // power-loss policy (ADR-040): restore steps still waiting after this start
      if (bt.rearm_pending || bt.resume_pending) {
        dl.append(h('dt', { text: t('dash.power_restore') }), h('dd', { text: bt.rearm_pending ? t('dash.pl_rearm_pending')
          : bt.resume_until ? t('dash.pl_resume_until', { time: fmtTime(bt.resume_until) }) : t('dash.pl_resume_pending') }));
      }
      if (st.signals) {
        // What the firmware drives on the status LED (logical state, not a measurement of the LED).
        const sg = st.signals;
        const dot = h('span', { class: 'led' + (sg.blink && sg.blink !== 'none' ? ' blink-' + sg.blink : ''), 'aria-hidden': 'true' });
        if (sg.led !== 'off') dot.style.background = sg.color;
        const extra = [sg.quiet ? t('led.quiet') : '', sg.buzzer ? t('led.buzzer_on') : '', sg.simulated ? t('led.simulated') : ''].filter(Boolean);
        dl.append(h('dt', { text: t('dash.signals') }), h('dd', null, dot, t('led.' + sg.led) + (extra.length ? ' · ' + extra.join(' · ') : '')));
      }
      stBody.append(dl);
    };
    // Mode card
    const modeBody = h('div', { class: 'modes' });
    const modeCard = h('section', { class: 'card' }, h('h2', { text: t('dash.mode') }), modeBody);
    // Rebuilt only when something changed: a poll every second would take the button away under the finger or the focus.
    let modeShown = null;
    const upMode = () => {
      const m = S.status ? S.status.mode : '';
      if (m === modeShown) return;
      modeShown = m;
      clear(modeBody);
      const btn = (mode, label) => h('button', { class: 'btn' + (m === mode ? ' sel' : ''), text: t(label), onclick: async () => {
        if (mode === 'auto' && !confirm(t('arm.confirm_auto'))) return;
        await cmd('POST', 'arm', { mode });
      } });
      modeBody.append(btn('manual', 'arm.manual'), btn('auto', 'arm.auto'), btn('service', 'arm.service'),
        h('button', { class: 'btn danger' + (m === 'disarmed' ? ' sel' : ''), text: t('arm.disarm'), onclick: () => cmd('POST', 'disarm', {}) }));
    };
    // Quick test of every enabled zone (service mode, ADR-041). Built once: polls only update text and buttons,
    // so the duration field keeps what is being typed.
    const testDur = h('input', { type: 'number', min: 1, step: 1, value: String(S.testDur || 10), 'aria-label': t('test.seconds'),
      oninput: () => { S.testDur = Math.round(Number(testDur.value)) || 10; } });
    const testInfo = h('p', { class: 'small' });
    const testStart = h('button', { class: 'btn primary', text: t('test.start'), onclick: () =>
      cmd('POST', 'service/test', { duration_s: Math.round(Number(testDur.value)) || 10, request_id: reqId() }, t('test.started')) });
    const testStop = h('button', { class: 'btn', text: t('test.stop'), onclick: () => cmd('POST', 'service/test/stop', {}) });
    const testCard = h('section', { class: 'card', hidden: true }, h('h2', { text: t('test.title') }),
      h('p', { class: 'muted small', text: t('test.note') }),
      h('div', { class: 'row' }, h('label', { class: 'cb' }, testDur, t('test.seconds')), testStart, testStop), testInfo);
    const upTest = () => {
      const st = S.status;
      testCard.hidden = !(st && st.mode === 'service');
      if (testCard.hidden) return;
      const run = st.service_test;
      const max = S.cfg ? S.cfg.limits.service_max_s : 600;
      testDur.max = String(max);
      testDur.disabled = !!run;
      testStop.hidden = !run;
      testStart.disabled = !!run || !!st.current || (st.queue || []).length > 0 || st.phase !== 'idle';
      const n = S.cfg ? S.cfg.zones.filter((z) => z.enabled).length : 0;
      testInfo.textContent = run
        ? t('test.progress', { cur: Math.min(run.done + 1, run.total), total: run.total, s: run.duration_s })
        : t('test.plan', { n, s: Math.round(Number(testDur.value)) || 10 });
    };
    // Alarms
    const alBody = h('div');
    const alCard = h('section', { class: 'card' }, h('h2', { text: t('dash.alarms') }), alBody);
    let alarmsShown = null;
    const upAlarms = () => {
      const al = (S.status && S.status.alarms) || [];
      const key = JSON.stringify(al);
      if (key === alarmsShown) return;
      alarmsShown = key;
      clear(alBody);
      if (!al.length) { alBody.append(h('p', { class: 'muted', text: t('alarm.none') })); return; }
      const ul = h('ul', { class: 'list' });
      for (const a of al) {
        ul.append(h('li', { class: 'alarm ' + a.severity },
          h('div', { class: 'row between' }, h('strong', { text: t('alarm.' + a.code) }),
            h('span', { class: 'badge ' + (a.severity === 'critical' ? 'bad' : 'warn'), text: t('sev.' + a.severity) })),
          h('div', { class: 'small muted', text: [a.detail, a.active ? t('alarm.active') : '', a.acked ? t('alarm.acked') : '',
            a.count > 1 ? '×' + a.count : '', a.raised_utc ? fmtTime(a.raised_utc) : ''].filter(Boolean).join(' · ') }),
          a.acked ? null : h('button', { class: 'btn', text: t('alarm.ack'), onclick: () => cmd('POST', 'alarms/' + a.id + '/ack', {}) })));
      }
      alBody.append(ul, h('div', { class: 'row' }, h('button', { class: 'btn', text: t('alarm.ack_all'), onclick: () => cmd('POST', 'alarms/ack_all', {}) })));
    };
    // Analog sensors (ADR-054); the card is there only when the controller has some.
    const sensorZones = (id) => {
      const s = S.cfg && (S.cfg.sensors || []).find((x) => x.id === id);
      return ((s && s.zones) || []).map((z) => (S.cfg.zones.find((x) => x.id === z) || { name: '#' + z }).name).join(', ');
    };
    const snBody = h('div');
    const snCard = h('section', { class: 'card', hidden: true }, h('h2', { text: t('sens.title') }), snBody);
    const upSensors = () => {
      const list = (S.status && S.status.sensors) || [];
      snCard.hidden = !list.length;
      clear(snBody).append(h('ul', { class: 'list' }, list.map((s) => h('li', null,
        h('div', { class: 'row between' }, h('span', { text: s.name }), h('strong', { class: 'reading', text: sensorValue(s) })),
        s.state === 'ok' ? null : h('div', { class: 'small' + (sensorDot(s) === 'bad' ? ' errors' : ' muted'), text: t('sens.state.' + s.state) }),
        s.alarm === 'low' || s.alarm === 'high' ? h('div', { class: 'small errors', text: t('alarm.sensor_' + s.alarm) }) : null,
        h('div', { class: 'small muted', text: [sensorZones(s.id), s.state === 'ok' ? '' : sensorCurrent(s), sensorAge(s)].filter(Boolean).join(' · ') })))));
    };
    // Flow meter (ADR-063); the card is there only when it is switched on.
    const flBody = h('div');
    const flCard = h('section', { class: 'card', hidden: true }, h('h2', { text: t('fm.card') }), flBody);
    const upFlow = () => {
      const f = S.status && S.status.flow;
      flCard.hidden = !f;
      if (!f) return;
      clear(flBody).append(h('div', { class: 'big', text: flowRate(f) }),
        h('div', { class: 'small' + (f.state === 'error' ? ' errors' : ' muted'), text: t('fm.state.' + f.state) + (f.hz ? ' · ' + fmtNum(f.hz, 1) + ' Hz' : '') }),
        h('div', { class: 'small', text: t('fm.total', { v: fmtLitres(f.total_l) }) + (f.total_since_utc ? ' ' + t('usage.since') + ' ' + fmtDate(f.total_since_utc) : '') }));
    };
    // Next runs
    const nrBody = h('div');
    const nrCard = h('section', { class: 'card' }, h('h2', { text: t('dash.next') }), nrBody);
    const upNext = () => {
      clear(nrBody);
      const st = S.status;
      if (!st || !S.cfg) return;
      const ul = h('ul', { class: 'list' });
      for (const n of st.next_runs) {
        const p = S.cfg.programs.find((x) => x.id === n.program_id);
        ul.append(h('li', { class: 'row between' }, h('span', { text: p ? p.name : '#' + n.program_id }), h('span', { text: fmtTime(n.utc) })));
      }
      if (!st.next_runs.length) ul.append(h('li', { class: 'muted', text: t('dash.none') }));
      nrBody.append(ul);
    };
    // Outputs / inputs
    const ioBody = h('div');
    const ioCard = h('section', { class: 'card' }, h('h2', { text: t('dash.outputs') }), ioBody);
    const upIo = () => {
      clear(ioBody);
      const st = S.status;
      if (!st) return;
      const outs = h('div', { class: 'outs' });
      for (const o of st.outputs) {
        const zone = o.zone_id && S.cfg ? S.cfg.zones.find((z) => z.id === o.zone_id) : null;
        outs.append(h('div', { class: 'out ' + o.state, title: o.confirmation },
          h('div', { text: o.ref }), h('strong', { text: t('out.' + o.state) }),
          h('div', { class: 'small', text: zone ? zone.name : t('role.' + o.role) })));
      }
      ioBody.append(outs, h('h3', { text: t('dash.inputs') }));
      const ins = h('div', { class: 'outs' });
      for (const i of st.inputs) {
        ins.append(h('div', { class: 'out' + (i.valid && i.active && i.function !== 'flow' ? ' on' : '') },
          h('div', { text: i.name || ('DI' + i.channel) }),
          h('strong', { text: i.function === 'flow' ? t('in.pulses') : !i.valid ? t('in.invalid') : i.active ? t('in.active') : t('in.inactive') }),
          h('div', { class: 'small', text: t('fn.' + i.function) })));
      }
      ioBody.append(ins);
    };
    main.append(h('div', { class: 'cols' }, h('div', null, stateCard, modeCard, testCard), h('div', null, alCard, flCard, snCard, nrCard), h('div', null, ioCard)));
    S.updaters.push(upState, upMode, upTest, upAlarms, upFlow, upSensors, upNext, upIo);
    let lastSec = -1;
    clearInterval(S.dashTick);  // exactly one countdown timer, whatever the number of re-renders
    S.dashTick = setInterval(() => {
      if (S.tab !== 'dash') { clearInterval(S.dashTick); S.dashTick = null; return; }
      const sec = Math.floor(remainingNow() + soakLeft());
      if (sec !== lastSec) { lastSec = sec; tickState(); }
    }, 250);
  }

  // ---------------------------------------------------------------- zones / programs
  function viewZones(main) {
    if (!S.cfg) { main.append(h('p', { text: t('cfg.loading') })); return; }
    if (!S.cfg.zones.length) { main.append(h('p', { class: 'muted', text: t('zone.none') })); return; }
    const grid = h('div', { class: 'grid' });
    for (const z of S.cfg.zones) {
      const badge = h('span', { class: 'badge' });
      const rem = h('div', { class: 'big' });
      const live = h('div', { class: 'now water' }, rem);
      const def = (S.zoneDur[z.id] || z.default_s) / 60;
      const dur = h('input', { type: 'number', min: 0.1, max: z.max_s / 60, step: 'any', value: String(+def.toFixed(2)),
        oninput: () => { S.zoneDur[z.id] = Math.round(parseFloat(dur.value) * 60); } });
      const card = h('section', { class: 'card' },
        h('div', { class: 'row between' }, h('h2', { text: z.name }), badge),
        z.description ? h('p', { class: 'muted small', text: z.description }) : null,
        live,
        h('div', { class: 'row' }, h('label', { class: 'cb' }, dur, t('zone.minutes')),
          h('span', { class: 'muted small', text: t('zone.max') + ' ' + fmtWords(z.max_s) })),
        h('div', { class: 'row' },
          h('button', { class: 'btn primary', disabled: !z.enabled, onclick: () => {
            const s = Math.round(parseFloat(dur.value) * 60);
            cmd('POST', 'zones/' + z.id + '/start', { duration_s: s, request_id: reqId() });
          } }, ico('play'), t('zone.start')),
          h('button', { class: 'btn', onclick: () => cmd('POST', 'zones/' + z.id + '/stop', {}) }, ico('square'), t('zone.stop'))));
      grid.append(card);
      const up = () => {
        const st = S.status;
        const active = st && st.current && st.current.zone_id === z.id;
        const queued = st && st.queue && st.queue.some((q) => q.zone_id === z.id);
        badge.textContent = !z.enabled ? t('zone.disabled') : active ? (st.phase === 'watering' ? t('zone.active') : t('zone.pending'))
          : queued ? t('zone.queued') : t('out.off');
        badge.className = 'badge' + (active ? ' water' : queued ? ' info' : '');
        card.className = 'card' + (active ? ' live' : '');
        live.hidden = !active;
        rem.textContent = active ? fmtDur(remainingNow()) : '';
      };
      S.updaters.push(up);
      up();
    }
    main.append(grid);
  }

  function viewPrograms(main) {
    if (!S.cfg) { main.append(h('p', { text: t('cfg.loading') })); return; }
    if (!S.cfg.programs.length) { main.append(h('p', { class: 'muted', text: t('prog.none') })); return; }
    const grid = h('div', { class: 'grid' });
    for (const p of S.cfg.programs) {
      const badge = h('span', { class: 'badge' });
      const next = h('span');
      const total = p.steps.reduce((a, s) => a + s.duration_s, 0);
      const today = p.steps.reduce((a, s) => a + adjustedSeconds(S.cfg, s), 0);
      grid.append(h('section', { class: 'card' },
        h('div', { class: 'row between' }, h('h2', { text: p.name }), badge),
        h('div', { class: p.enabled ? null : 'dim' },
          fact('clock', h('strong', { text: p.start_times.join(' · ') || '—' })),
          fact('days', dayMarks(p)),
          fact('timer', p.steps.length + ' ' + t('prog.steps') + ' · ' + t('prog.total') + ' ' + fmtWords(total),
            today !== total ? h('div', { class: 'small muted', text: t('prog.today') + ' ' + fmtWords(today) }) : null),
          fact('programs', t('prog.next') + ': ', next)),
        h('div', { class: 'row' },
          h('button', { class: 'btn primary', onclick: () => cmd('POST', 'programs/' + p.id + '/start', { request_id: reqId() }) }, ico('play'), t('prog.start')),
          h('button', { class: 'btn', onclick: () => cmd('POST', 'programs/' + p.id + '/stop', {}) }, ico('square'), t('prog.stop')))));
      const up = () => {
        const st = S.status;
        const running = st && ((st.current && st.current.program_id === p.id) || st.queue.some((q) => q.program_id === p.id));
        badge.textContent = !p.enabled ? t('prog.disabled') : running ? t('prog.running') : t('prog.enabled');
        badge.className = 'badge' + (running ? ' water' : p.enabled ? ' ok' : '');
        const n = st && st.next_runs.find((x) => x.program_id === p.id);
        next.textContent = n && n.utc ? fmtTime(n.utc) : '—';
      };
      S.updaters.push(up);
      up();
    }
    main.append(grid);
  }

  // ---------------------------------------------------------------- history
  const EVENT_TONE = { zone_started: 'water', program_started: 'water', stop_all: 'bad', alarm_raised: 'bad', config_rejected: 'bad',
    command_rejected: 'warn', program_skipped: 'warn', alarm_cleared: 'ok', alarm_acked: 'ok', config_applied: 'ok', mode_changed: 'info', input_changed: 'info' };
  function viewHistory(main) {
    const tbody = h('tbody');
    const note = h('p', { class: 'muted small' });
    const CAP = 1000;  // events kept and rendered (DOM size on phones)
    const zname = (id) => { const z = S.cfg && S.cfg.zones.find((x) => x.id === id); return z ? z.name : '#' + id; };
    const pname = (id) => { const p = S.cfg && S.cfg.programs.find((x) => x.id === id); return p ? p.name : '#' + id; };
    const codeText = (c) => { const k = 'code.' + c, s = t(k); return s === k ? c : s; };  // others stay technical codes
    const row = (e) => {
      const what = [e.zone_id ? zname(e.zone_id) : '', e.program_id ? pname(e.program_id) : '',
        e.type.startsWith('alarm') ? t('alarm.' + e.code) : codeText(e.code), e.detail, e.value ? String(e.value) : ''].filter(Boolean).join(' · ');
      return h('tr', null, h('td', { class: 'muted', text: e.utc ? fmtTime(e.utc) : '+' + Math.round(e.mono_ms / 1000) + ' s' }),
        h('td', null, h('span', { class: 'dot ' + (EVENT_TONE[e.type] || ''), 'aria-hidden': 'true' }), t('ev.' + e.type)), h('td', { text: t('origin.' + e.origin) }), h('td', { text: what }));
    };
    const draw = () => {
      clear(tbody);
      for (const e of S.events.slice().reverse()) tbody.append(row(e));
    };
    // New events: prepend their rows only (newest first), drop the oldest rows beyond CAP.
    const addNew = (evs) => {
      for (const e of evs) tbody.prepend(row(e));
      while (tbody.rows.length > S.events.length) tbody.deleteRow(tbody.rows.length - 1);
    };
    const older = h('button', { class: 'btn', type: 'button', text: t('hist.older'), onclick: async () => {
      if (!S.events.length) return;
      older.disabled = true;
      const r = await api('GET', 'history?limit=100&before=' + S.events[0].seq);
      older.disabled = false;
      if (!r.ok) return;
      S.events = r.data.events.concat(S.events);
      // Paging back never drops the newest events; it stops at the cap instead.
      older.hidden = r.data.events.length < 100 || S.events.length >= CAP;
      draw();
    } });
    const setNote = (persistent) => { note.textContent = t(persistent ? 'hist.persistent' : 'hist.ram'); };
    const reset = async () => {
      const r = await api('GET', 'history?limit=100');
      if (!r.ok) return false;
      S.events = r.data.events;
      S.lastSeq = S.events.length ? S.events[S.events.length - 1].seq : r.data.last_seq;
      older.hidden = r.data.events.length < 100;
      setNote(r.data.persistent);
      draw();
      return true;
    };
    let busy = false;  // one history request at a time (slow links: no piling up behind the 3 s timer)
    const load = async () => {
      if (busy) return;
      busy = true;
      try { await loadOnce(); } finally { busy = false; }
    };
    const loadOnce = async () => {
      if (!S.histLoaded) { S.histLoaded = await reset(); return; }
      const r = await api('GET', 'history?since=' + S.lastSeq + '&limit=100');
      if (!r.ok) return;
      if (r.data.last_seq < S.lastSeq) { S.histLoaded = await reset(); return; }  // device history reset
      for (const e of r.data.events) { S.events.push(e); S.lastSeq = Math.max(S.lastSeq, e.seq); }
      if (S.events.length > CAP) S.events.splice(0, S.events.length - CAP);
      setNote(r.data.persistent);
      if (r.data.events.length) addNew(r.data.events);
      if (r.data.events.length === 100) await loadOnce();
    };
    main.append(h('section', { class: 'card' }, note, h('table', { class: 'hist' }, h('thead', null, h('tr', null,
      h('th', { text: t('hist.time') }), h('th', { text: t('hist.event') }), h('th', { text: t('hist.origin') }),
      h('th', { text: t('hist.detail') }))), tbody), h('div', { class: 'row' }, older)));
    draw();
    load();
    clearInterval(S.histTimer);
    S.histTimer = setInterval(() => { if (S.tab === 'history') load(); else clearInterval(S.histTimer); }, 3000);
  }

  // ---------------------------------------------------------------- subpages
  // Long tabs are split into subpages with a second row of tabs, so one long list does not push the rest out of reach.
  const SUBPAGES = { config: ['general', 'zones', 'programs', 'inputs', 'net', 'signals', 'display'], system: ['general', 'usage', 'tokens', 'ota', 'diag'] };
  const SUB_LABEL = { config: 'cfg.sub.', system: 'sys.sub.' };
  function showSub(tab, pg) {
    S.sub[tab] = pg;
    history.replaceState(null, '', '#' + tab + '/' + pg);  // a link to the subpage; no history entry per click
    render();
  }
  // counts: save errors per subpage (configuration only); a subpage with errors shows their number.
  function subTabs(tab, counts) {
    const cur = S.sub[tab], n = counts || {};
    return h('nav', { class: 'subtabs', 'aria-label': t(SUB_LABEL[tab] + 'nav') }, SUBPAGES[tab].map((pg) => h('button', {
      type: 'button', class: (pg === cur ? 'active' : '') + (n[pg] ? ' has-err' : ''), 'aria-current': pg === cur ? 'page' : null,
      text: t(SUB_LABEL[tab] + pg) + (n[pg] ? ' (' + n[pg] + ')' : ''), onclick: () => showSub(tab, pg) })));
  }

  // ---------------------------------------------------------------- configuration editor
  function outputOptions(sel) {
    const opts = [h('option', { value: '', text: t('cfg.none_output') })];
    for (const d of (S.inventory && S.inventory.outputs) || []) {
      for (let ch = 1; ch <= d.channels; ch++) {
        const v = d.id + ':' + ch;
        opts.push(h('option', { value: v, text: v + (d.simulated ? ' (sim)' : ''), selected: sel === v }));
      }
    }
    return opts;
  }
  const refStr = (r) => (r ? r.driver + ':' + r.channel : '');
  const strRef = (s) => { if (!s) return null; const i = s.lastIndexOf(':'); return { driver: s.slice(0, i), channel: parseInt(s.slice(i + 1), 10) }; };

  // Which element edits obj[key] (key '' = the box of a whole item): save errors are shown at that element.
  const CONTROLS = new WeakMap();
  function ref(obj, key, el) {
    if (!CONTROLS.has(obj)) CONTROLS.set(obj, new Map());
    CONTROLS.get(obj).set(String(key), el);
    return el;
  }
  function bindText(obj, key, attrs) {
    return ref(obj, key, h('input', Object.assign({ type: 'text', value: obj[key] == null ? '' : obj[key], oninput: (e) => { obj[key] = e.target.value; markDirty(); } }, attrs || {})));
  }
  // A number that may be missing: an empty field removes it. per = stored units per unit shown (millibars are edited in
  // bars). done() is called after every change.
  function bindOpt(obj, key, per, done, attrs) {
    return ref(obj, key, h('input', Object.assign({ type: 'number', step: 'any', inputmode: 'text', value: obj[key] == null ? '' : String(obj[key] / per),
      oninput: (e) => {
        if (e.target.value === '') delete obj[key];
        else obj[key] = per === 1 ? Number(e.target.value) : Math.round(Number(e.target.value) * per);
        markDirty();
        if (done) done();
      } }, attrs || {})));
  }
  function bindNum(obj, key, attrs) {
    return ref(obj, key, h('input', Object.assign({ type: 'number', value: String(obj[key]), oninput: (e) => { obj[key] = e.target.value === '' ? null : Number(e.target.value); markDirty(); } }, attrs || {})));
  }
  function bindBool(obj, key, label) {
    return h('label', { class: 'cb' }, ref(obj, key, h('input', { type: 'checkbox', checked: !!obj[key], onchange: (e) => { obj[key] = e.target.checked; markDirty(); } })), label);
  }
  function bindSelect(obj, key, options) {
    return ref(obj, key, h('select', { onchange: (e) => { obj[key] = e.target.value; markDirty(); } },
      options.map(([v, l]) => h('option', { value: v, text: l, selected: obj[key] === v }))));
  }
  const F = (label, input) => h('label', { class: 'f' }, label, input);
  let dirtyEl = null;
  function markDirty() { S.dirty = true; if (dirtyEl) dirtyEl.hidden = false; }

  // The configuration subpages and the RS485 tab edit one copy of the configuration (S.edit); one Save sends all of it.
  // Validation paths look like "programs[1].steps[0].duration_s" or "mqtt.host": the first segment names the card.
  function cfgPageOf(path) {
    const head = String(path || '').split(/[.[]/)[0];
    return { zones: 'zones', programs: 'programs', inputs: 'inputs', network: 'net', mqtt: 'net', signals: 'signals', display: 'display', rain: 'inputs', flow: 'inputs', rs485: 'rs485', sensors: 'rs485' }[head] || 'general';
  }
  const EDIT_TABS = ['config', 'rs485'];
  function startEdit() {
    if (!S.edit) { S.edit = clone(S.cfg); S.editRev = S.cfgRev; S.dirty = false; }
    dirtyEl = h('span', { class: 'badge warn', text: t('cfg.unsaved'), hidden: !S.dirty });
    return S.edit;
  }
  // Save errors. Per field: [label, rule]. The rule words the message: [min, max] or a function returning it, a number =
  // longest text in bytes, a string = text key describing the format. The firmware decides (config.cpp); this only explains.
  const hard = (k, dflt) => (S.limits && S.limits[k]) || dflt;
  const FIELDS = {
    device_name: ['cfg.device_name', 32], language: ['cfg.language'], adjust_pct: ['cfg.adjust', [0, 200]],
    'adjust_monthly.pct[]': ['cfg.adjust_monthly', [0, 200]],
    'time.tz_name': ['cfg.tz_name', 48], 'time.tz_posix': ['cfg.tz_posix', 'fh.tz'], 'time.sntp_server': ['cfg.sntp_server', 'fh.host'],
    'limits.zone_max_s': ['cfg.zone_max', () => [60, hard('hard_zone_max_s', 7200)]],
    'limits.cycle_max_s': ['cfg.cycle_max', () => [60, hard('hard_cycle_max_s', 14400)]],
    'limits.gap_s': ['cfg.gap', () => [0, hard('hard_gap_max_s', 600)]],
    'limits.service_max_s': ['cfg.service_max', () => [5, hard('hard_service_max_s', 600)]],
    'master.output': ['cfg.output'], 'master.lead_s': ['cfg.lead', [0, 30]], 'master.lag_s': ['cfg.lag', [0, 30]],
    'power_loss.resume': ['cfg.pl_resume'], 'power_loss.resume_window_min': ['cfg.pl_window', [5, 240]],
    'signals.led_brightness_pct': ['cfg.led_brightness', [1, 100]], 'signals.led_night_pct': ['cfg.led_night', [0, 100]],
    'signals.quiet_start': ['cfg.quiet_start'], 'signals.quiet_end': ['cfg.quiet_end'],
    zones: ['cfg.zones'], 'zones[].name': ['cfg.name', 32], 'zones[].description': ['cfg.description', 96], 'zones[].type': ['cfg.type'],
    'zones[].output': ['cfg.output'], 'zones[].max_s': ['cfg.max_s', () => [1, S.edit.limits.zone_max_s]],
    'zones[].default_s': ['cfg.default_s', (z) => [1, z.max_s]], 'zones[].cycle_s': ['cfg.cycle_s', (z) => [60, z.max_s]],
    'zones[].soak_s': ['cfg.soak_s', (z) => [z.cycle_s ? 60 : 0, 14400]], 'zones[].adjust_pct': ['cfg.zone_adjust', [0, 200]],
    programs: ['cfg.programs'], 'programs[].name': ['cfg.name', 32], 'programs[].steps': ['cfg.steps'], 'programs[].weekdays': ['cfg.weekdays'],
    'programs[].day_rule': ['cfg.day_rule'], 'programs[].interval_days': ['cfg.interval_days', [2, 30]],
    'programs[].interval_start': ['cfg.interval_start'], 'programs[].season_from': ['cfg.season'], 'programs[].season_to': ['cfg.season'],
    'programs[].start_times': ['cfg.start_times'], 'programs[].steps[].zone_id': ['cfg.zone'],
    'programs[].steps[].duration_s': ['cfg.duration_s', (s) => [1, (S.edit.zones.find((z) => z.id === s.zone_id) || {}).max_s]],
    'rain.delay_s': ['cfg.rain_delay', [10, 600]],
    'inputs[].name': ['cfg.name', 32], 'inputs[].function': ['cfg.function'], 'inputs[].debounce_ms': ['cfg.debounce', [0, 10000]],
    'inputs[].invert': ['cfg.invert'],
    'flow.input': ['fm.input'], 'flow.pulses_per_litre': ['fm.ppl', [1, 100000]], 'flow.offset_hz': ['fm.offset', [-100, 100]],
    'network.hostname': ['cfg.hostname', 'fh.hostname'], 'network.ip': ['cfg.ip', 'fh.ip'], 'network.netmask': ['cfg.netmask', 'fh.netmask'],
    'network.gateway': ['cfg.gateway', 'fh.ip'], 'network.dns': ['cfg.dns', 'fh.ip'], 'network.mode': ['cfg.net_mode'],
    'network.wifi_ssid': ['cfg.wifi_ssid', 32],
    'mqtt.host': ['cfg.host', 'fh.host'], 'mqtt.port': ['cfg.port', [1, 65535]], 'mqtt.username': ['cfg.username', 64],
    'mqtt.client_id': ['cfg.client_id', 'fh.client_id'], 'mqtt.base_topic': ['cfg.base_topic', 'fh.topic'],
    'mqtt.discovery_prefix': ['cfg.discovery_prefix', 'fh.topic'],
    'display.chip': ['od.chip'], 'display.address': ['od.address'], 'display.brightness_pct': ['od.brightness', [1, 100]],
    'display.night_pct': ['od.night', [0, 100]], 'display.page_s': ['od.page_s', [3, 60]], 'display.off_min': ['od.off_min', [0, 240]],
    'display.watering': ['od.watering'],
    'rs485.baud': ['rs.baud'], 'rs485.parity': ['rs.parity'], 'rs485.modules': ['rs.modules'],
    'rs485.modules[].name': ['rs.name', 32], 'rs485.modules[].address': ['rs.address', [1, 247]],
    sensors: ['sens.title'], 'sensors[].name': ['rs.name', 32], 'sensors[].type': ['sens.type'], 'sensors[].module': ['sens.module'],
    'sensors[].channel': ['sens.channel'], 'sensors[].unit': ['sens.unit', 16], 'sensors[].zones': ['sens.zones'],
    'sensors[].min_mbar': ['sens.min', [-1000, 100000]], 'sensors[].max_mbar': ['sens.max', [-1000, 100000]],
    'sensors[].offset_mbar': ['sens.offset', [-1000, 1000]], 'sensors[].value_4ma': ['sens.min', [-1e6, 1e6]],
    'sensors[].value_20ma': ['sens.max', [-1e6, 1e6]], 'sensors[].offset': ['sens.offset', [-1e6, 1e6]],
    'sensors[].alarm_low': ['sens.alarm_low', [-1e6, 1e6]], 'sensors[].alarm_high': ['sens.alarm_high', [-1e6, 1e6]],
    'sensors[].alarm_hysteresis': ['sens.alarm_hyst'], 'sensors[].filter_s': ['sens.filter', [0, 600]],
    'sensors[].max_age_s': ['sens.max_age', [2, 3600]], 'sensors[].decimals': ['sens.decimals', [0, 4]],
  };
  // Clearer texts than the general one of the code, for single fields.
  const FIELD_TEXT = {
    'master.output unknown_ref': 'fe.pick_output', 'zones[].output unknown_ref': 'fe.pick_output', 'zones[].output required': 'fe.pick_output',
    'zones[].output duplicate': 'fe.output_taken',
    'zones[].cycle_s range': 'fe.cycle_range', 'programs[].steps empty': 'fe.no_steps', 'programs[].steps[].zone_id duplicate': 'fe.zone_twice',
    'programs[].steps[].zone_id unknown_ref': 'fe.zone_gone', 'programs[].start_times duplicate': 'fe.time_twice',
    'flow.input unknown_ref': 'fe.pick_input', 'sensors[].module unknown_ref': 'fe.module_gone', 'sensors[].channel duplicate': 'fe.channel_taken',
    'rs485.modules[].address duplicate': 'fe.address_taken', 'sensors[].max_mbar range': 'fe.span', 'sensors[].alarm_hysteresis range': 'fe.hyst',
  };
  const CARD_LABEL = { adjust_pct: 'cfg.adjust_card', adjust_monthly: 'cfg.adjust_card', time: 'cfg.time', limits: 'cfg.limits', master: 'cfg.master',
    power_loss: 'cfg.power_loss', rain: 'cfg.rain', flow: 'fm.title', network: 'cfg.network', mqtt: 'cfg.mqtt' };
  // Follows the path in the edited configuration once, right after the refused save. The objects on the way are kept
  // instead of the numbers in the path: those point elsewhere as soon as an item is removed or moved.
  function locateError(f) {
    const chain = [];
    let o = S.edit;
    for (const key of String(f.path || '').match(/[^.[\]]+/g) || []) {
      if (!o || typeof o !== 'object') break;
      chain.push([o, key]);
      o = o[key];
    }
    return { path: f.path, code: f.code, chain, value: o, field: String(f.path || '').replace(/\[\d+\]/g, '[]') };
  }
  // Errors of an item that was removed since the save are gone with it.
  const openErrors = () => (S.cfgErrors || []).filter((f) => f.chain.every(([o], i) => !i || Object.values(f.chain[i - 1][0]).includes(o)));
  // The item (zone, step, ...) that holds the field.
  const errorOwner = (f) => (f.chain.length ? f.chain[f.chain.length - 1][0] : S.edit);
  function errorWhere(f) {
    const [root, ...rest] = f.chain, out = [];
    if (!root) return out;
    const named = (x) => (x.name ? '„' + x.name + '”' : '');
    const item = (i) => (rest[i] ? rest[i][0] : null);
    if (CARD_LABEL[root[1]]) out.push(t(CARD_LABEL[root[1]]));
    if ((root[1] === 'zones' || root[1] === 'programs') && item(1)) out.push(['#' + item(1).id, named(item(1))].filter(Boolean).join(' '));
    if (root[1] === 'inputs' && item(1)) out.push('DI' + item(1).channel);
    if (root[1] === 'sensors' && item(1)) out.push(named(item(1)) || t('sens.title') + ' #' + item(1).id);
    if (root[1] === 'rs485' && item(2)) out.push(named(item(2)) || t('rs.address_n', { a: item(2).address }));
    if (f.field.startsWith('programs[].steps[]') && item(3)) out.push(t('cfg.step_n', { n: item(2).indexOf(item(3)) + 1 }));
    const label = FIELDS[f.field];
    if (label) out.push(t(label[0], { u: root[1] === 'sensors' && item(1) ? sensorUnit(item(1)) : '' }));
    else if (f.path) out.push(f.path);
    if (f.field === 'adjust_monthly.pct[]') out.push(t('months').split(',')[Number(rest[1][1])]);
    return out;
  }
  function errorText(f) {
    const v = f.value, rule = (FIELDS[f.field] || [])[1], per = f.field.endsWith('_mbar') ? 1000 : 1;
    const num = (n) => (S.lang === 'pl' ? String(n / per).replace('.', ',') : String(n / per));
    const own = FIELD_TEXT[f.field + ' ' + f.code];
    if (f.code === 'range') {
      const lim = typeof rule === 'function' ? rule(errorOwner(f)) : Array.isArray(rule) ? rule : null;
      if (own && !(lim && own === 'fe.span' && (v < lim[0] || v > lim[1]))) return t(own, { v: num(v), max: lim ? num(lim[1]) : '' });
      // Inside the limits known here: another rule of the firmware refused it, so no range is claimed.
      if (lim && typeof v === 'number' && lim[1] != null && (v < lim[0] || v > lim[1])) return t('fe.range_of', { v: num(v), min: num(lim[0]), max: num(lim[1]) });
    }
    if (own) return t(own);
    if (v === '' && ['length', 'format', 'required'].includes(f.code)) return t('fe.blank');
    if (f.code === 'length' && typeof rule === 'number') return t('fe.too_long', { max: rule });
    if (f.code === 'format' && typeof rule === 'string') return t('fe.format') + ': ' + t(rule);
    if (f.code === 'type' && typeof v === 'number') return t('fe.integer');
    return t('fe.' + f.code);
  }
  // The closest element on the page: the field itself, else the list or the box of the item it belongs to.
  function errorTarget(f) {
    for (let i = f.chain.length - 1; i >= 0; i--) {
      const m = CONTROLS.get(f.chain[i][0]);
      for (const key of m ? [f.chain[i][1], ''] : []) { const el = m.get(key); if (el && el.isConnected) return el; }
    }
    return null;
  }
  function markErrors() {
    openErrors().forEach((f, i) => {
      const el = errorTarget(f);
      if (!el) return;
      const msg = h('span', { class: 'field-err', id: 'field-err-' + i, text: errorText(f) });
      el.classList.add('invalid');
      const label = el.closest('label'), step = el.closest('.step'), details = el.closest('details');
      if (details) details.open = true;
      if (el.matches('input, select')) {
        el.setAttribute('aria-invalid', 'true');
        el.setAttribute('aria-describedby', [el.getAttribute('aria-describedby'), msg.id].filter(Boolean).join(' '));
      }
      if (el.matches('.card, .sub')) el.firstChild.after(msg);
      else if (step) step.after(msg);
      else if (label && label.classList.contains('cb')) label.append(msg);
      else el.before(msg);  // above the field: the fields of one row stay on one line
    });
  }
  function goToError(f) {
    const pg = cfgPageOf(f.path);
    if (pg === 'rs485') { S.tab = 'rs485'; location.hash = 'rs485'; render(); } else { S.tab = 'config'; showSub('config', pg); }
    const el = errorTarget(f);
    if (!el) return;
    el.scrollIntoView({ block: 'center' });
    const field = el.matches('input, select') ? el : el.querySelector('input, select');
    if (field) field.focus({ preventScroll: true });
  }
  // Save errors stay listed in both tabs until the next save or discard; each one links to its field.
  function cfgErrorBox() {
    const list = openErrors();
    if (!list.length) return null;
    return h('div', { class: 'errors', role: 'alert' }, h('strong', { text: t('cfg.errors') }),
      h('ul', null, list.map((f) => {
        if (!f.chain.length) return h('li', { text: errorText(f) });  // the whole configuration, e.g. too large
        const pg = cfgPageOf(f.path), page = t(pg === 'rs485' ? 'tab.rs485' : 'cfg.sub.' + pg);
        const where = [page, ...errorWhere(f)].filter((x, i, all) => x !== all[i - 1]);
        return h('li', null, h('button', { type: 'button', class: 'linkbtn', text: where.join(' › '), onclick: () => goToError(f) }), h('div', { text: errorText(f) }));
      })));
  }
  async function saveConfig() {
    const hadErrors = !!S.cfgErrors;  // a new attempt replaces the old list, as before the split
    S.cfgErrors = null;
    // The revision the edit started from, not the newest one known: S.cfg may have been read again since then, and
    // changes made elsewhere must end in a conflict instead of being overwritten.
    const r = await api('PUT', 'config', { expected_revision: S.editRev, config: S.edit });
    if (r.ok) {
      toast(r.data.persisted ? t('cfg.saved', { rev: r.data.revision }) : t('cfg.not_persisted'), !r.data.persisted);
      await loadConfig();
      S.edit = null; S.dirty = false;
      render();
    } else if (r.data && r.data.fields) {
      S.cfgErrors = r.data.fields.map(locateError);
      render();
      const box = $('view').querySelector('.errors');
      if (box) box.scrollIntoView({ behavior: 'smooth', block: 'center' });
    } else {
      if (hadErrors) render();
      toast(errText(r), true);
    }
  }
  // A file from older firmware knows nothing about (some of) the sensors. Without the section they stay as they are;
  // with it, the file decides, but sensors it cannot contain are not dropped without asking.
  function adoptSensors(c) {
    const now = S.cfg.sensors || [];
    if (!c.flow) c.flow = clone(S.cfg.flow);
    if (!Array.isArray(c.sensors)) {
      c.sensors = clone(now);
      if (!c.rs485) c.rs485 = clone(S.cfg.rs485);
    } else if (!(c.sensor_schema >= 2)) {
      const lost = now.filter((x) => x.type !== 'pressure' && !c.sensors.some((y) => y.id === x.id && y.type === x.type));
      if (lost.length && !confirm(t('cfg.import_sensors', { list: lost.map((x) => x.name).join(', ') }))) return false;
    }
    for (const s of c.sensors) if (s.zones) s.zones = s.zones.filter((id) => c.zones.some((z) => z.id === id));
    c.sensor_schema = 2;
    return true;
  }
  const saveButtons = () => [
    h('button', { class: 'btn primary', text: t('cfg.save'), onclick: saveConfig }),
    h('button', { class: 'btn', text: t('cfg.discard'), onclick: () => { S.edit = null; S.dirty = false; S.cfgErrors = null; render(); } })];

  function viewConfig(main) {
    if (!S.cfg) { main.append(h('p', { text: t('cfg.loading') })); return; }
    const c = startEdit();
    const rerender = () => render();
    const errCount = {};
    for (const f of openErrors()) { const pg = cfgPageOf(f.path); errCount[pg] = (errCount[pg] || 0) + 1; }
    const errBox = cfgErrorBox();
    const toolbar = h('div', { class: 'row' }, saveButtons(),
      h('button', { class: 'btn', text: t('cfg.export'), onclick: () => {
        const blob = new Blob([JSON.stringify(S.cfg, null, 2)], { type: 'application/json' });
        const a = h('a', { href: URL.createObjectURL(blob), download: 'gardencontrol-config-r' + S.cfgRev + '.json' });
        document.body.append(a); a.click(); a.remove();
      } }),
      h('label', { class: 'btn' }, t('cfg.import'), h('input', { type: 'file', accept: 'application/json', hidden: true, onchange: async (e) => {
        const f = e.target.files[0];
        // The exported file is indented; the limit applies to the compact form that is sent and stored.
        const tooLarge = (bytes, max) => { if (bytes > max) toast(t('err.payload_too_large'), true); return bytes > max; };
        if (!f || tooLarge(f.size, 262144)) return;
        try {
          const c = JSON.parse(await f.text());
          if (tooLarge(new Blob([JSON.stringify(c)]).size, 24576)) return;
          const ok = c && typeof c === 'object' && !Array.isArray(c) &&
            ['zones', 'programs', 'inputs'].every((k) => Array.isArray(c[k])) &&
            ['limits', 'master', 'mqtt'].every((k) => c[k] && typeof c[k] === 'object');
          if (!ok) { toast(t('err.invalid_config'), true); return; }
          if (!adoptSensors(c)) return;
          S.edit = c; S.editRev = S.cfgRev; S.dirty = true; S.cfgErrors = null; render();
        } catch (err) { toast(t('err.bad_json'), true); }
      } })),
      h('button', { class: 'btn danger', text: t('cfg.reset'), onclick: async () => {
        const v = prompt(t('cfg.reset_prompt'));
        if (v !== 'RESET') return;
        const r = await cmd('POST', 'config/reset', { confirm: 'RESET', expected_revision: S.cfgRev });
        if (r.ok) { await loadConfig(); S.edit = null; S.cfgErrors = null; render(); }
      } }), dirtyEl);

    const days = t('days').split(',');
    const general = h('section', { class: 'card' }, h('h2', { text: t('cfg.general') }), h('div', { class: 'fields' },
      F(t('cfg.device_name'), bindText(c, 'device_name', { maxlength: 32 })),
      F(t('cfg.language'), bindSelect(c, 'language', [['pl', 'Polski'], ['en', 'English']]))));
    // Configuration exported by older firmware has none of the fields of ADR-047/048.
    if (!c.adjust_monthly) c.adjust_monthly = { enabled: false, pct: Array(12).fill(100) };
    const months = t('months').split(',');
    const adjust = h('section', { class: 'card' }, h('h2', { text: t('cfg.adjust_card') }),
      h('p', { class: 'muted small', text: t('cfg.adjust_note') }),
      h('div', { class: 'fields' }, F(t('cfg.adjust'), bindNum(c, 'adjust_pct', { min: 0, max: 200 }))),
      h('div', { class: 'checks' }, h('label', { class: 'cb' }, h('input', { type: 'checkbox', checked: c.adjust_monthly.enabled,
        onchange: (e) => { c.adjust_monthly.enabled = e.target.checked; markDirty(); rerender(); } }), t('cfg.adjust_monthly'))),
      c.adjust_monthly.enabled ? h('div', { class: 'fields months' }, months.map((m, i) =>
        F(m + ' (%)', bindNum(c.adjust_monthly.pct, i, { min: 0, max: 200 })))) : null);
    const presets = [['', '—'], ['Europe/Warsaw|CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Warsaw'],
      ['Europe/Berlin|CET-1CEST,M3.5.0,M10.5.0/3', 'Europe/Berlin'], ['Europe/London|GMT0BST,M3.5.0/1,M10.5.0', 'Europe/London'],
      ['UTC|UTC0', 'UTC']];
    const time = h('section', { class: 'card' }, h('h2', { text: t('cfg.time') }), h('div', { class: 'fields' },
      F(t('cfg.tz_preset'), h('select', { onchange: (e) => { if (!e.target.value) return; const [n, p] = e.target.value.split('|');
        c.time.tz_name = n; c.time.tz_posix = p; markDirty(); rerender(); } }, presets.map(([v, l]) => h('option', { value: v, text: l })))),
      F(t('cfg.tz_name'), bindText(c.time, 'tz_name', { maxlength: 48 })),
      F(t('cfg.tz_posix'), bindText(c.time, 'tz_posix', { maxlength: 64 })),
      bindBool(c.time, 'sntp_enabled', t('cfg.sntp')),
      F(t('cfg.sntp_server'), bindText(c.time, 'sntp_server', { maxlength: 64 }))));
    const L = S.limits || {};
    const limits = h('section', { class: 'card' }, h('h2', { text: t('cfg.limits') }), h('div', { class: 'fields' },
      F(t('cfg.zone_max'), bindNum(c.limits, 'zone_max_s', { min: 60, max: L.hard_zone_max_s })),
      F(t('cfg.cycle_max'), bindNum(c.limits, 'cycle_max_s', { min: 60, max: L.hard_cycle_max_s })),
      F(t('cfg.gap'), bindNum(c.limits, 'gap_s', { min: 0, max: L.hard_gap_max_s })),
      F(t('cfg.service_max'), bindNum(c.limits, 'service_max_s', { min: 5, max: L.hard_service_max_s }))));
    const master = h('section', { class: 'card' }, h('h2', { text: t('cfg.master') }), h('div', { class: 'fields' },
      bindBool(c.master, 'enabled', t('cfg.enabled')),
      F(t('cfg.output'), ref(c.master, 'output', h('select', { onchange: (e) => { c.master.output = strRef(e.target.value); markDirty(); } }, outputOptions(refStr(c.master.output))))),
      F(t('cfg.lead'), bindNum(c.master, 'lead_s', { min: 0, max: 30 })),
      F(t('cfg.lag'), bindNum(c.master, 'lag_s', { min: 0, max: 30 }))));

    if (!c.power_loss) c.power_loss = { rearm: false, resume: false, resume_window_min: 60 };
    const power = h('section', { class: 'card' }, h('h2', { text: t('cfg.power_loss') }),
      h('p', { class: 'muted small', text: t('cfg.power_loss_note') }),
      h('div', { class: 'checks' },
        bindBool(c.power_loss, 'rearm', t('cfg.pl_rearm')),
        bindBool(c.power_loss, 'resume', t('cfg.pl_resume'))),
      h('div', { class: 'fields' },
        F(t('cfg.pl_window'), bindNum(c.power_loss, 'resume_window_min', { min: 5, max: 240 }))));

    if (!c.signals) c.signals = {};  // configuration from firmware without local signalling
    // The time picker of the browser. An incomplete or cleared time never reaches the configuration: the field goes back to
    // the last full one. No showPicker() on a click: with the list open, Chrome drops the digits typed into the field.
    const timeInput = (obj, key, attrs) => ref(obj, key, h('input', { type: 'time', value: obj[key] || '', ...attrs,
      oninput: (e) => { if (e.target.value) { obj[key] = e.target.value; markDirty(); } },
      onblur: (e) => { if (!e.target.value) e.target.value = obj[key] || ''; } }));
    const signals = h('section', { class: 'card' }, h('h2', { text: t('cfg.signals') }),
      h('p', { class: 'muted small', text: t('cfg.signals_note') }),
      h('details', { class: 'small' }, h('summary', { text: t('cfg.led_legend') }), h('ul', null, ['disarmed', 'manual_idle', 'service_idle',
        'auto_idle', 'watering', 'warning', 'fault', 'stop', 'armed', 'arm_refused'].map((k) => h('li', { text: t('led.' + k) })))),
      h('div', { class: 'checks' },
        bindBool(c.signals, 'led_enabled', t('cfg.led_enabled')),
        bindBool(c.signals, 'led_breathe', t('cfg.led_breathe')),
        bindBool(c.signals, 'buzzer_enabled', t('cfg.buzzer_enabled')),
        bindBool(c.signals, 'beep_stop', t('cfg.beep_stop')),
        bindBool(c.signals, 'beep_arm', t('cfg.beep_arm')),
        bindBool(c.signals, 'beep_fault', t('cfg.beep_fault')),
        bindBool(c.signals, 'beep_watering', t('cfg.beep_watering')),
        bindBool(c.signals, 'quiet_enabled', t('cfg.quiet_enabled'))),
      h('div', { class: 'fields' },
        F(t('cfg.led_brightness'), bindNum(c.signals, 'led_brightness_pct', { min: 1, max: 100 })),
        F(t('cfg.led_night'), bindNum(c.signals, 'led_night_pct', { min: 0, max: 100 })),
        F(t('cfg.quiet_start'), timeInput(c.signals, 'quiet_start')),
        F(t('cfg.quiet_end'), timeInput(c.signals, 'quiet_end'))));

    const zones = ref(c, 'zones', h('section', { class: 'card' }, h('h2', { text: t('cfg.zones') })));
    c.zones.forEach((z, i) => {
      if (z.adjust_pct == null) z.adjust_pct = 100;
      zones.append(ref(z, '', h('div', { class: 'sub' }, h('div', { class: 'row between' }, h('strong', { text: '#' + z.id }),
        h('button', { class: 'btn danger', text: t('cfg.remove'), onclick: () => {
          c.zones.splice(i, 1);
          for (const s of c.sensors || []) if (s.zones) s.zones = s.zones.filter((id) => id !== z.id);
          markDirty(); rerender();
        } })),
      h('div', { class: 'fields' },
        F(t('cfg.name'), bindText(z, 'name', { maxlength: 32 })),
        F(t('cfg.description'), bindText(z, 'description', { maxlength: 96 })),
        F(t('cfg.type'), bindSelect(z, 'type', [['sprinkler', t('type.sprinkler')], ['drip', t('type.drip')], ['other', t('type.other')]])),
        F(t('cfg.output'), ref(z, 'output', h('select', { onchange: (e) => { z.output = strRef(e.target.value); markDirty(); } }, outputOptions(refStr(z.output))))),
        F(t('cfg.default_s'), bindNum(z, 'default_s', { min: 1 })),
        F(t('cfg.max_s'), bindNum(z, 'max_s', { min: 1 })),
        F(t('cfg.cycle_s'), bindNum(z, 'cycle_s', { min: 0, max: z.max_s })),
        F(t('cfg.soak_s'), bindNum(z, 'soak_s', { min: 0, max: 14400 })),
        F(t('cfg.zone_adjust'), bindNum(z, 'adjust_pct', { min: 0, max: 200 })),
        bindBool(z, 'enabled', t('cfg.enabled'))))));
    });
    zones.append(h('p', { class: 'muted small', text: t('cfg.cycle_note') }));
    zones.append(h('button', { class: 'btn', text: t('cfg.add_zone'), onclick: () => {
      const id = c.zones.reduce((m, z) => Math.max(m, z.id), 0) + 1;
      c.zones.push({ id, name: (S.lang === 'en' ? 'Zone ' : 'Sekcja ') + id, description: '', type: 'sprinkler', output: null,
        enabled: true, default_s: 600, max_s: Math.min(1800, c.limits.zone_max_s), cycle_s: 0, soak_s: 0, adjust_pct: 100 });
      markDirty(); rerender();
    } }));

    // "MM-DD" as day and month lists; the day is shortened to the length of the new month.
    const monthDayInput = (p, key) => {
      const set = (m, d) => {
        const last = new Date(Date.UTC(2028, m, 0)).getUTCDate();  // 2028: 29 February can be chosen
        p[key] = String(m).padStart(2, '0') + '-' + String(Math.min(d, last)).padStart(2, '0');
        markDirty(); rerender();
      };
      const m = Number(p[key].slice(0, 2)), d = Number(p[key].slice(3)), last = new Date(Date.UTC(2028, m, 0)).getUTCDate();
      const label = t('cfg.' + key);
      return ref(p, key, h('div', { class: 'row' }, h('span', { class: 'small muted', text: label }),
        h('select', { 'aria-label': label + ': ' + t('cfg.day'), onchange: (e) => set(m, Number(e.target.value)) },
          Array.from({ length: last }, (_, i) => h('option', { value: i + 1, text: i + 1, selected: i + 1 === d }))),
        h('select', { 'aria-label': label + ': ' + t('cfg.month'), onchange: (e) => set(Number(e.target.value), d) },
          months.map((n, i) => h('option', { value: i + 1, text: n, selected: i + 1 === m })))));
    };
    const programs = ref(c, 'programs', h('section', { class: 'card' }, h('h2', { text: t('cfg.programs') })));
    c.programs.forEach((p, i) => {
      for (const [k, v] of [['day_rule', 'weekdays'], ['interval_days', 2], ['interval_start', ''], ['season_from', ''], ['season_to', '']])
        if (p[k] == null) p[k] = v;
      const steps = ref(p, 'steps', h('div'));
      p.steps.forEach((s, si) => {
        steps.append(h('div', { class: 'step' },
          ref(s, 'zone_id', h('select', { 'aria-label': t('cfg.step_zone'), onchange: (e) => { s.zone_id = parseInt(e.target.value, 10); markDirty(); } },
            c.zones.map((z) => h('option', { value: z.id, text: z.name, selected: z.id === s.zone_id })))),
          bindNum(s, 'duration_s', { min: 1, 'aria-label': t('cfg.step_duration') }), h('span', { class: 'muted small', text: 's' }),
          h('button', { class: 'btn icon', text: '↑', title: t('cfg.move_up'), 'aria-label': t('cfg.move_up'), disabled: si === 0,
            onclick: () => { p.steps.splice(si - 1, 0, p.steps.splice(si, 1)[0]); markDirty(); rerender(); } }),
          h('button', { class: 'btn danger icon', text: '×', title: t('cfg.remove'), 'aria-label': t('cfg.remove'),
            onclick: () => { p.steps.splice(si, 1); markDirty(); rerender(); } })));
      });
      const wd = ref(p, 'weekdays', h('div', { class: 'days', role: 'group', 'aria-label': t('cfg.weekdays') }, days.map((d, di) => h('label', null, h('input', { type: 'checkbox', checked: p.weekdays.includes(di + 1),
        onchange: (e) => { const set = new Set(p.weekdays); if (e.target.checked) set.add(di + 1); else set.delete(di + 1);
          p.weekdays = Array.from(set).sort(); markDirty(); } }), h('span', { text: d })))));
      const rule = ref(p, 'day_rule', h('select', { 'aria-label': t('cfg.day_rule'), onchange: (e) => {
        p.day_rule = e.target.value;
        if (p.day_rule === 'interval' && !p.interval_start) { const n = localDate(); p.interval_start = n.year + '-' + n.month + '-' + n.day; }
        markDirty(); rerender(); } }, ['weekdays', 'interval', 'odd', 'even'].map((r) => h('option', { value: r, text: t('rule.' + r), selected: p.day_rule === r }))));
      const ruleFields = p.day_rule === 'weekdays' ? wd : p.day_rule === 'interval' ? h('div', { class: 'fields' },
        F(t('cfg.interval_days'), bindNum(p, 'interval_days', { min: 2, max: 30 })),
        F(t('cfg.interval_start'), ref(p, 'interval_start', h('input', { type: 'date', value: p.interval_start, oninput: (e) => { p.interval_start = e.target.value; markDirty(); } }))))
        : p.day_rule === 'odd' ? h('p', { class: 'muted small', text: t('cfg.odd_note') }) : null;
      const season = h('div', { class: 'checks' }, h('label', { class: 'cb' }, h('input', { type: 'checkbox', checked: !!(p.season_from || p.season_to),
        onchange: (e) => { p.season_from = e.target.checked ? '05-01' : ''; p.season_to = e.target.checked ? '09-30' : ''; markDirty(); rerender(); } }), t('cfg.season')),
        p.season_from ? monthDayInput(p, 'season_from') : null, p.season_to ? monthDayInput(p, 'season_to') : null);
      const times = ref(p, 'start_times', h('div', { class: 'times', role: 'group', 'aria-label': t('cfg.start_times') }, p.start_times.map((st, si) => h('span', null,
        timeInput(p.start_times, si, { 'aria-label': t('cfg.start_times') + ' ' + (si + 1) }),
        h('button', { class: 'btn danger icon', text: '×', title: t('cfg.remove'), 'aria-label': t('cfg.remove') + ' ' + st,
          onclick: () => { p.start_times.splice(si, 1); markDirty(); rerender(); } }))),
      h('button', { class: 'btn', text: t('cfg.add_time'), disabled: p.start_times.length >= (L.max_start_times || 8), onclick: () => {
        // An hour after the last one; a time already in the list would be refused as a duplicate.
        const last = p.start_times[p.start_times.length - 1] || '05:00';
        let hour = Number(last.slice(0, 2)), next;
        do { hour = (hour + 1) % 24; next = String(hour).padStart(2, '0') + last.slice(2); } while (p.start_times.includes(next));
        p.start_times.push(next); markDirty(); rerender(); } })));
      programs.append(ref(p, '', h('div', { class: 'sub' }, h('div', { class: 'row between' }, h('strong', { text: '#' + p.id }),
        h('button', { class: 'btn danger', text: t('cfg.remove'), onclick: () => { c.programs.splice(i, 1); markDirty(); rerender(); } })),
      h('div', { class: 'fields' }, F(t('cfg.name'), bindText(p, 'name', { maxlength: 32 })), bindBool(p, 'enabled', t('cfg.enabled')),
        bindBool(p, 'interleave', t('cfg.interleave'))),
      h('h3', { text: t('cfg.start_times') }), times, h('h3', { text: t('cfg.day_rule') }), h('div', { class: 'row' }, rule), ruleFields, season, h('h3', { text: t('cfg.steps') }), steps,
      h('button', { class: 'btn', text: t('cfg.add_step'), disabled: !c.zones.length, onclick: () => {
        p.steps.push({ zone_id: c.zones[0].id, duration_s: 600 }); markDirty(); rerender(); } }))));
    });
    programs.append(h('button', { class: 'btn', text: t('cfg.add_program'), onclick: () => {
      const id = c.programs.reduce((m, p) => Math.max(m, p.id), 0) + 1;
      c.programs.push({ id, name: 'Program ' + id, enabled: false, steps: [], weekdays: [1, 2, 3, 4, 5, 6, 7], start_times: ['06:00'], interleave: true,
        day_rule: 'weekdays', interval_days: 2, interval_start: '', season_from: '', season_to: '' });
      markDirty(); rerender();
    } }));

    const inputs = h('section', { class: 'card' }, h('h2', { text: t('cfg.inputs') }),
      h('p', { class: 'muted small', text: t('cfg.inputs_note') }));
    if (!c.rain) c.rain = { interrupt: true, delay_s: 60 };  // imported from older firmware
    inputs.append(h('div', { class: 'sub' }, h('strong', { text: t('cfg.rain') }),
      h('div', { class: 'fields' }, bindBool(c.rain, 'interrupt', t('cfg.rain_interrupt')),
        F(t('cfg.rain_delay'), bindNum(c.rain, 'delay_s', { min: 10, max: 600 }))),
      h('p', { class: 'muted small', text: t('cfg.rain_note') })));
    for (const inp of c.inputs) {
      inputs.append(ref(inp, '', h('div', { class: 'sub' }, h('strong', { text: 'DI' + inp.channel }), h('div', { class: 'fields' },
        F(t('cfg.name'), bindText(inp, 'name', { maxlength: 32 })),
        F(t('cfg.function'), bindSelect(inp, 'function', [['none', t('fn.none')], ['rain', t('fn.rain')], ['stop', t('fn.stop')], ['arm', t('fn.arm')]])),
        F(t('cfg.debounce'), bindNum(inp, 'debounce_ms', { min: 0, max: 10000 })),
        bindBool(inp, 'invert', t('cfg.invert')), bindBool(inp, 'enabled', t('cfg.enabled'))),
        c.flow.enabled && c.flow.input === inp.channel ? h('p', { class: 'muted small', text: t('fm.owns') }) : null)));
    }

    const wifiPw = h('input', { type: 'password', autocomplete: 'new-password', maxlength: 64 });
    const net = h('section', { class: 'card' }, h('h2', { text: t('cfg.network') }), h('p', { class: 'muted small', text: t('cfg.network_note') }),
      h('div', { class: 'fields' }, F(t('cfg.hostname'), bindText(c.network, 'hostname', { maxlength: 32 })), bindBool(c.network, 'dhcp', t('cfg.dhcp')),
        F(t('cfg.ip'), bindText(c.network, 'ip')), F(t('cfg.netmask'), bindText(c.network, 'netmask')),
        F(t('cfg.gateway'), bindText(c.network, 'gateway')), F(t('cfg.dns'), bindText(c.network, 'dns')),
        F(t('cfg.net_mode'), bindSelect(c.network, 'mode', [['ethernet', t('net.ethernet')], ['wifi', t('net.wifi')], ['both', t('net.both')]])),
        F(t('cfg.wifi_ssid'), bindText(c.network, 'wifi_ssid', { maxlength: 32 }))),
      h('p', { class: 'muted small', text: t('cfg.wifi_note') }),
      h('div', { class: 'row end' }, F(t('cfg.wifi_password') + ' (' + (S.secrets && S.secrets.wifi_password_set ? t('cfg.mqtt_password_set') : t('cfg.mqtt_password_unset')) + ')', wifiPw),
        h('button', { class: 'btn', text: t('cfg.set_wifi_password'), onclick: async () => {
          const r = await cmd('POST', 'secrets/wifi', { password: wifiPw.value }, t('cfg.saved', { rev: S.cfgRev }));
          wifiPw.value = '';
          if (r.ok) { await loadConfig(); }
        } })));
    const mqPw = h('input', { type: 'password', autocomplete: 'new-password', maxlength: 128 });
    const mqtt = h('section', { class: 'card' }, h('h2', { text: t('cfg.mqtt') }), h('div', { class: 'fields' },
      bindBool(c.mqtt, 'enabled', t('cfg.enabled')), F(t('cfg.host'), bindText(c.mqtt, 'host', { maxlength: 64 })),
      F(t('cfg.port'), bindNum(c.mqtt, 'port', { min: 1, max: 65535 })), F(t('cfg.username'), bindText(c.mqtt, 'username', { maxlength: 64 })),
      F(t('cfg.client_id'), bindText(c.mqtt, 'client_id', { maxlength: 64 })), F(t('cfg.base_topic'), bindText(c.mqtt, 'base_topic', { maxlength: 64 })),
      bindBool(c.mqtt, 'discovery', t('cfg.discovery')), F(t('cfg.discovery_prefix'), bindText(c.mqtt, 'discovery_prefix', { maxlength: 64 })),
      bindBool(c.mqtt, 'allow_arm', t('cfg.allow_arm'))),
    h('div', { class: 'row end' }, F(t('cfg.mqtt_password') + ' (' + (S.secrets && S.secrets.mqtt_password_set ? t('cfg.mqtt_password_set') : t('cfg.mqtt_password_unset')) + ')', mqPw),
      h('button', { class: 'btn', text: t('cfg.set_password'), onclick: async () => {
        const r = await cmd('POST', 'secrets/mqtt', { password: mqPw.value }, t('cfg.saved', { rev: S.cfgRev }));
        mqPw.value = '';
        if (r.ok) { await loadConfig(); }
      } })));

    // Every card is built on each render (a few hundred nodes); only the current subpage's cards go into the page.
    const pages = {
      general: () => h('div', { class: 'grid two' }, general, time, limits, master, adjust, power),
      zones: () => zones, programs: () => programs, inputs: () => h('div', { class: 'cols' }, h('div', null, inputs), h('div', null, flowPage(c))),
      net: () => h('div', { class: 'grid two' }, net, mqtt), signals: () => signals, display: () => displayPage(c),
    };
    main.append(subTabs('config', errCount), h('div', { class: 'card' }, toolbar, errBox), (pages[S.sub.config] || pages.general)());
  }

  // ---------------------------------------------------------------- flow meter (ADR-063)
  // The form edits S.edit.flow; the live part comes with every status poll and never rebuilds a field being typed in.
  function flowPage(c) {
    const f = c.flow;
    const used = (ch) => { const i = c.inputs.find((x) => x.channel === ch); return i && i.function !== 'none' ? i.function : ''; };
    const count = (S.inventory && S.inventory.inputs) || c.inputs.length;
    const input = ref(f, 'input', h('select', { onchange: (e) => { f.input = Number(e.target.value); markDirty(); render(); } },
      h('option', { value: '0', text: t('fm.pick'), selected: !f.input }),
      Array.from({ length: count }, (_, i) => i + 1).map((ch) => h('option', { value: String(ch), selected: f.input === ch, disabled: !!used(ch) && f.input !== ch,
        text: 'DI' + ch + (used(ch) ? ' (' + t('fn.' + used(ch)) + ')' : '') }))));
    const ppl = bindNum(f, 'pulses_per_litre', { min: 1, max: 100000, step: 'any' });

    // What runs now is the saved configuration; until the form is saved the readings belong to it.
    const live = h('p', { class: 'reading' }), state = h('p', { class: 'muted small' }), measured = h('p');
    const litres = h('input', { type: 'number', min: 0, step: 'any', inputmode: 'decimal' });
    const result = h('p', { class: 'small', role: 'status' });
    const reset = async (what, done) => {
      const r = await cmd('POST', 'flow/' + what, {}, t(done));
      if (r.ok) { result.textContent = ''; poll(); }
    };
    const calibrate = () => {
      const m = S.status && S.status.flow && S.status.flow.measurement, l = Number(litres.value);
      if (!m || !m.pulses || !(l > 0)) { result.textContent = t('fm.cal_missing'); return; }
      const v = Math.round((m.pulses - (f.offset_hz || 0) * m.flow_s) / l * 10) / 10;
      if (!(v >= 1 && v <= 100000)) { result.textContent = t('fm.cal_range'); return; }
      f.pulses_per_litre = v;
      ppl.value = String(v);
      markDirty();
      result.textContent = t('fm.cal_done', { v: fmtNum(v, 1) });
    };
    const running = h('div', { class: 'sub' }, h('strong', { text: t('fm.reading') }), live, state, measured,
      h('div', { class: 'row' }, h('button', { type: 'button', class: 'btn', text: t('fm.measure'), onclick: () => reset('measure', 'fm.measure_done') }),
        h('button', { type: 'button', class: 'btn', text: t('fm.reset'), onclick: () => { if (confirm(t('fm.reset_confirm'))) reset('reset', 'usage.reset_done'); } })),
      h('details', { class: 'small' }, h('summary', { text: t('fm.cal') }), h('p', { class: 'muted', text: t('fm.cal_note') }),
        h('div', { class: 'row end' }, F(t('fm.cal_litres'), litres), h('button', { type: 'button', class: 'btn', text: t('fm.cal_apply'), onclick: calibrate })), result));
    const off = h('p', { class: 'muted small', text: t('fm.off_hint') });
    const up = () => {
      const x = S.status && S.status.flow;
      running.hidden = !x;
      off.hidden = !!x;
      if (!x) return;
      const m = x.measurement;
      live.textContent = flowRate(x);
      state.textContent = 'DI' + x.input + ' · ' + t('fm.state.' + x.state) + (x.hz ? ' · ' + fmtNum(x.hz, 1) + ' Hz' : '');
      measured.textContent = t('fm.measured', { l: fmtNum(m.litres, 2), n: String(m.pulses), s: fmtWords(m.flow_s) }) + ' ' + t('fm.total', { v: fmtLitres(x.total_l) }) + '.';
    };
    up();
    S.updaters.push(up);
    return h('section', { class: 'card' }, h('h2', { text: t('fm.title') }), h('p', { class: 'muted small', text: t('fm.note') }),
      h('div', { class: 'checks' }, ref(f, '', bindBool(f, 'enabled', t('fm.enabled')))),
      h('div', { class: 'fields' }, F(t('fm.input'), input), F(t('fm.ppl'), ppl), F(t('fm.offset'), bindNum(f, 'offset_hz', { min: -100, max: 100, step: 'any' }))),
      h('p', { class: 'muted small', text: t('fm.formula') }), off, running,
      h('details', { class: 'small' }, h('summary', { text: t('fm.wiring') }), h('ul', null, ['1', '2', '3', '4'].map((k) => h('li', { text: t('fm.wiring.' + k) })))));
  }

  // ---------------------------------------------------------------- status display (ADR-061)
  function drawFrame(cv, hex) {
    const g = cv.getContext('2d'), img = g.createImageData(128, 64);
    for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) {
      const at = ((y >> 3) * 128 + x) * 2, on = (parseInt(hex.slice(at, at + 2), 16) >> (y & 7)) & 1, i = (y * 128 + x) * 4;
      img.data[i] = on ? 170 : 0; img.data[i + 1] = on ? 225 : 0; img.data[i + 2] = on ? 255 : 0; img.data[i + 3] = 255;
    }
    g.putImageData(img, 0, 0);
  }
  function displayPage(c) {
    if (!c.display) return h('section', { class: 'card' }, h('p', { class: 'muted', text: t('od.missing') }));
    const d = c.display;
    const intSelect = (key, options) => ref(d, key, h('select', { onchange: (e) => { d[key] = Number(e.target.value); markDirty(); } },
      options.map(([v, l]) => h('option', { value: String(v), text: l, selected: d[key] === v }))));
    const sensors = [[0, t('od.sensor_first')]].concat((c.sensors || []).map((s) => [s.id, s.name]));
    if (!sensors.some(([v]) => v === d.sensor)) sensors.push([d.sensor, '#' + d.sensor]);
    const settings = h('section', { class: 'card' }, h('h2', { text: t('od.title') }), h('p', { class: 'muted small', text: t('od.note') }),
      h('div', { class: 'checks' }, bindBool(d, 'enabled', t('od.enabled')), bindBool(d, 'rotate', t('od.rotate')), bindBool(d, 'night_dim', t('od.night_dim'))),
      h('div', { class: 'fields' },
        F(t('od.chip'), bindSelect(d, 'chip', [['sh1106', 'SH1106 (1,3″)'], ['ssd1306', 'SSD1306 (0,96″)']])),
        F(t('od.address'), intSelect('address', [[0, t('od.address_auto')], [60, '0x3C'], [61, '0x3D']])),
        F(t('od.brightness'), bindNum(d, 'brightness_pct', { min: 1, max: 100 })),
        F(t('od.night'), bindNum(d, 'night_pct', { min: 0, max: 100 })),
        F(t('od.page_s'), bindNum(d, 'page_s', { min: 3, max: 60 })),
        F(t('od.off_min'), bindNum(d, 'off_min', { min: 0, max: 240 }))),
      h('details', { class: 'small' }, h('summary', { text: t('od.wiring') }), h('ul', null, ['1', '2', '3'].map((k) => h('li', { text: t('od.wiring.' + k) })))));

    const cv = h('canvas', { class: 'oled', width: 128, height: 64, role: 'img', 'aria-label': t('od.preview') });
    const badge = h('span', { class: 'badge' }), info = h('p', { class: 'muted small' });
    const act = (what, done) => h('button', { type: 'button', class: 'btn', text: t('od.' + what), onclick: () => cmd('POST', 'display/' + what, {}, t(done)) });
    const preview = h('section', { class: 'card' }, h('div', { class: 'row between' }, h('h2', { text: t('od.preview') }), badge), cv, info,
      h('div', { class: 'row' }, act('next', 'od.next_done'), act('test', 'od.test_done')));
    const load = async () => {
      const r = await api('GET', 'display');
      if (!cv.isConnected) return;
      if (r.ok) {
        const x = r.data;
        badge.className = 'badge ' + (x.state === 'ok' ? 'ok' : x.state === 'error' ? 'bad' : '');
        badge.textContent = t('od.state.' + x.state) + (x.state === 'ok' && x.address ? ', 0x' + x.address.toString(16).toUpperCase() : '') + (x.simulated ? ' (sim)' : '');
        info.textContent = x.state === 'off' ? t('od.off_hint') : x.asleep ? t('od.asleep') : x.state === 'error' ? t('od.error_hint') : '';
        drawFrame(cv, x.frame);
      }
      setTimeout(() => { if (cv.isConnected && S.token) load(); }, 1000);
    };
    setTimeout(load, 0);  // after the page is in the document

    const list = h('div', null, d.pages.map((p, i) => h('div', { class: 'row between oled-page' }, bindBool(p, 'enabled', t('od.page.' + p.page)),
      p.page === 'sensor' && (c.sensors || []).length > 1 ? intSelect('sensor', sensors) : null,
      h('button', { type: 'button', class: 'btn', text: '↑', disabled: i === 0, title: t('od.up'), 'aria-label': t('od.up') + ': ' + t('od.page.' + p.page), onclick: () => {
        d.pages.splice(i - 1, 0, d.pages.splice(i, 1)[0]); markDirty(); render();
      } }))));
    const idle = h('section', { class: 'card' }, h('h2', { text: t('od.idle') }), h('p', { class: 'muted small', text: t('od.idle_note') }), list);
    const events = h('section', { class: 'card' }, h('h2', { text: t('od.events') }), h('div', { class: 'fields' },
      F(t('od.watering'), bindSelect(d, 'watering', ['time', 'queue', 'alternate'].map((v) => [v, t('od.watering.' + v)])))),
    h('div', { class: 'checks' }, h('label', { class: 'cb' }, h('input', { type: 'checkbox', checked: true, disabled: true }), t('od.ev_alarm')),
      bindBool(d, 'soak', t('od.ev_soak')), bindBool(d, 'rain', t('od.ev_rain')), bindBool(d, 'disarmed', t('od.ev_disarmed'))));
    return h('div', { class: 'grid two' }, settings, preview, idle, events);
  }

  // ---------------------------------------------------------------- RS485 field bus (ADR-052)
  // The form edits S.edit.rs485 like a configuration subpage; GET rs485 refreshes only the live parts (bus state,
  // readings, scan), so a field being typed in is never rebuilt.
  const RS_FACTORY = 1;  // kRs485FactoryAddress in the firmware
  function rsReading(ch) {
    if (ch.unit === 'uA') return fmtNum(ch.value / 1000, 2) + ' mA';
    if (ch.unit === 'mV') return fmtNum(ch.value / 1000, 3) + ' V';
    return String(ch.value) + (ch.unit ? '' : ' ?');  // raw code; "?" = range not read yet
  }
  const rsVersion = (v) => (v ? ' · ' + t('rs.version', { v: (v / 100).toFixed(2) }) : '');
  function viewRs485(main) {
    if (!S.cfg) { main.append(h('p', { text: t('cfg.loading') })); return; }
    const c = startEdit();
    const rs = c.rs485;
    const updates = [];  // called with the answer of GET rs485
    const tag = (el, cls, text) => { clear(el).append(h('span', { class: 'dot ' + cls, 'aria-hidden': 'true' }), text); };

    const busTag = h('span', { class: 'tag' }), busStats = h('p', { class: 'muted small' });
    updates.push((d) => {
      tag(busTag, { ok: 'ok', starting: 'warn', port_error: 'bad' }[d.bus] || '', t('rs.bus.' + d.bus));
      const s = d.stats;
      busStats.textContent = d.bus === 'off' ? '' : t('rs.stats', { n: s.requests, lost: s.timeouts, bad: s.crc_errors + s.bad_replies }) +
        (d.echo ? ' · ' + t('rs.echo') : '');
    });
    const bus = h('section', { class: 'card' },
      h('div', { class: 'row between' }, h('h2', { text: t('rs.bus') }), busTag),
      h('div', { class: 'checks' }, bindBool(rs, 'enabled', t('rs.enable'))),
      h('div', { class: 'fields' },
        F(t('rs.baud'), ref(rs, 'baud', h('select', { onchange: (e) => { rs.baud = Number(e.target.value); markDirty(); } },
          [4800, 9600, 19200, 38400, 57600, 115200].map((b) => h('option', { value: b, text: String(b), selected: rs.baud === b }))))),
        F(t('rs.parity'), bindSelect(rs, 'parity', ['none', 'even', 'odd'].map((p) => [p, t('rs.parity.' + p)])))),
      h('p', { class: 'muted small', text: t('rs.bus_note') }), busStats);

    const newModule = (address) => ({ address, name: t('rs.new_name', { a: address }), type: 'analog8', enabled: true });
    const addModule = (address) => { rs.modules.push(newModule(address)); markDirty(); render(); };
    // Saves one change at once, on top of the stored configuration; unsaved edits in the form get it too and stay unsaved.
    const saveNow = async (change, done) => {
      if (!S.dirty) {  // with unsaved edits a change made elsewhere must still end in a conflict
        await loadConfig();
        if (S.editRev !== S.cfgRev) { S.edit = clone(S.cfg); S.editRev = S.cfgRev; }
      }
      const next = clone(S.cfg), base = S.cfgRev;
      for (const x of [next, S.edit]) {
        if (!x) continue;
        change(x.rs485, x.sensors);
      }
      const r = await api('PUT', 'config', { expected_revision: base, config: next });
      if (!r.ok) { markDirty(); toast(errText(r), true); render(); return; }  // the change is in the form: Save tries again
      await loadConfig();
      if (!S.dirty) S.edit = null;
      else if (S.editRev === base) S.editRev = r.data.revision;  // the unsaved edits contain this change too
      toast(done); render();
    };
    // New modules all answer at the factory address, so the controller moves each one to a free address (ADR-056). It
    // confirms the new address on the bus before the configuration changes.
    const moveModule = async (from, change, done) => {
      if (S.rsMoving) return;
      S.rsMoving = true;
      apply();
      let a = null;
      const r = await api('POST', 'rs485/assign', { address: from });
      if (!r.ok) toast(errText(r), true);
      for (let i = 0; r.ok && i < 40; i++) {
        await new Promise((ok) => setTimeout(ok, 500));
        const s = await api('GET', 'rs485');
        if (s.ok) { S.rsLive = s.data; a = s.data.assign; if (a.state !== 'running') break; }
      }
      S.rsMoving = false;
      if (a && a.state === 'done') await saveNow((bus2, sens) => change(bus2, sens, a.to), t(done, { a: a.to }));
      else if (r.ok) toast(t('rs.assign.' + ((a && a.error) || 'module_lost')), true);
      apply();
    };
    const addFound = (address) => {
      const add = (b, to) => { if (!b.modules.some((m) => m.address === to)) b.modules.push(newModule(to)); };
      if (address === RS_FACTORY) moveModule(address, (b, sens, to) => add(b, to), 'rs.added_at');
      else saveNow((b) => add(b, address), t('rs.added_at', { a: address }));
    };
    const leaveFactory = () => moveModule(RS_FACTORY, (b, sens, to) => {
      for (const m of b.modules) if (m.address === RS_FACTORY) m.address = to;
      for (const s of sens) if (s.module === RS_FACTORY) s.module = to;
    }, 'rs.moved_to');
    const inList = (a) => rs.modules.some((m) => m.address === a);
    const canAdd = rs.modules.length < 8;

    const scanBtn = (label, last) => h('button', { class: 'btn', disabled: true, text: t(label), onclick: async () => {
      const r = await api('POST', 'rs485/scan', { first: 1, last });
      if (!r.ok) toast(errText(r), true);
      refresh();
    } });
    const quick = scanBtn('rs.scan_quick', 32), full = scanBtn('rs.scan_full', 247);
    const scanOut = h('div', { 'aria-live': 'polite' });
    let scanKey = null;
    updates.push((d) => {
      const s = d.scan, on = d.bus === 'ok';
      quick.disabled = full.disabled = !on || s.state === 'running';
      if (S.rsMoving) quick.disabled = full.disabled = true;
      const key = JSON.stringify([on, s, !!S.rsMoving]);
      if (key === scanKey) return;
      scanKey = key;
      clear(scanOut);
      if (!on) { scanOut.append(h('p', { class: 'muted small', text: t('rs.scan_off') })); return; }
      if (s.state === 'idle') return;
      if (s.state === 'running') {
        const bar = h('div');
        bar.style.width = (100 * (s.next - s.first) / (s.last - s.first + 1)).toFixed(0) + '%';
        scanOut.append(h('p', { class: 'small', text: t('rs.scanning', { a: s.next, last: s.last }) }), h('div', { class: 'progress' }, bar));
      }
      if (s.found.length) {
        scanOut.append(h('ul', { class: 'list' }, s.found.map((f) => h('li', null, h('div', { class: 'row between' },
          h('div', null, h('strong', { text: t('rs.address_n', { a: f.address }) }),
            h('div', { class: 'small muted', text: t('rs.type.' + f.type) + rsVersion(f.version) })),
          f.type !== 'analog8' ? h('span', { class: 'badge', text: t('rs.unsupported') })
            : inList(f.address) ? h('span', { class: 'badge ok', text: t('rs.listed') })
              : h('button', { class: 'btn', disabled: !canAdd || !!S.rsMoving, text: t(S.rsMoving ? 'rs.assigning' : 'rs.add'), onclick: () => addFound(f.address) }))))));
      } else if (s.state === 'done') scanOut.append(h('p', { text: t('rs.scan_none') }));
      if (s.garbled) scanOut.append(h('p', { class: 'errors', text: t('rs.scan_garbled', { n: s.garbled }) }));
    });
    const scan = h('section', { class: 'card' }, h('h2', { text: t('rs.scan') }),
      h('p', { class: 'muted small', text: t('rs.scan_note') }), h('div', { class: 'row' }, quick, full), scanOut);

    const moduleBox = (m, i) => {
      const state = h('span', { class: 'tag' }), body = h('div');
      // Only for the saved module: the button moves what answers on the bus, not what is typed in the form.
      const move = h('button', { class: 'btn', text: t('rs.move'), onclick: leaveFactory });
      const factory = h('div', { class: 'note', hidden: true }, h('p', { class: 'small', text: t('rs.factory_note') }), move);
      updates.push((d) => {
        const l = d.modules.find((x) => x.address === m.address);
        factory.hidden = m.address !== RS_FACTORY || !l || !l.online;
        move.disabled = !!S.rsMoving;
        move.textContent = t(S.rsMoving ? 'rs.assigning' : 'rs.move');
        clear(body);
        if (!l) { tag(state, '', t(S.dirty ? 'rs.mod.unsaved' : d.bus === 'off' ? 'rs.mod.bus_off' : 'rs.mod.waiting')); return; }
        if (!l.enabled) { tag(state, '', t('rs.mod.disabled')); return; }
        if (l.online) tag(state, 'ok', t('rs.mod.online') + rsVersion(l.version));
        else if (!l.channels && l.failed_polls < 3) tag(state, '', t('rs.mod.waiting'));
        else tag(state, 'bad', t('rs.mod.offline'));
        if (!l.channels) return;
        if (!l.online) body.append(h('p', { class: 'small errors', text: t('rs.stale', { s: fmtWords(l.age_ms / 1000) }) }));
        body.append(h('div', { class: 'chans' + (l.online ? '' : ' dim') }, l.channels.map((ch, k) => h('div', { class: 'chan' },
          h('span', { class: 'muted small', text: t('rs.input', { n: k + 1 }) }), h('strong', { text: rsReading(ch) }),
          h('span', { class: 'muted small', text: ch.range === undefined ? t('rs.range.unknown') : t('rs.range.' + ch.range) })))));
      });
      return ref(m, '', h('div', { class: 'sub' },
        h('div', { class: 'row between' }, h('strong', { text: t('rs.address_n', { a: m.address }) + ' · ' + t('rs.type.' + m.type) }), state),
        h('div', { class: 'fields' }, F(t('rs.name'), bindText(m, 'name', { maxlength: 32 })),
          F(t('rs.address'), bindNum(m, 'address', { min: 1, max: 247 })), bindBool(m, 'enabled', t('rs.mod_enabled'))),
        factory, body, h('div', { class: 'row' }, h('button', { class: 'btn danger', text: t('rs.remove'), onclick: () => { rs.modules.splice(i, 1); markDirty(); render(); } }))));
    };
    const freeAddress = () => { let a = 1; while (inList(a)) a++; return a; };
    const modules = h('section', { class: 'card' },
      h('div', { class: 'row between' }, h('h2', { text: t('rs.modules') }),
        h('button', { class: 'btn', disabled: !canAdd, text: t('rs.add_manual'), onclick: () => addModule(freeAddress()) })),
      rs.modules.length ? rs.modules.map(moduleBox) : h('p', { class: 'muted', text: t('rs.modules_none') }));

    // Linear 4-20 mA transmitters on the module inputs (ADR-054, ADR-057). The firmware converts the current; the form
    // edits, and shows what its scale makes of the present signal before it is saved.
    const channelFree = (module, n, self) => !c.sensors.some((x) => x !== self && x.module === module && x.channel === n);
    const typeName = (type) => t('sens.type.' + type);
    const applyType = (s, p) => {
      for (const k of ['min_mbar', 'max_mbar', 'offset_mbar', 'value_4ma', 'value_20ma', 'offset', 'unit', 'decimals', 'alarm_low', 'alarm_high', 'alarm_hysteresis']) delete s[k];
      s.type = p.type;
      const k = scaleOf(s);
      s[k.v4] = p.example_4ma * k.per;
      s[k.v20] = p.example_20ma * k.per;
      s[k.offset] = 0;
      if (k.per === 1) s.unit = p.unit;
    };
    const sensorBox = (s, i) => {
      const k = scaleOf(s), prof = S.sensorTypes.find((p) => p.type === s.type) || S.sensorTypes[0];
      const relabel = [];  // labels with the unit follow the unit field
      const U = (key) => { const el = h('span'), up = () => { el.textContent = t(key, { u: sensorUnit(s) || '…' }); }; relabel.push(up); up(); return el; };
      const state = h('span', { class: 'tag' }), value = h('strong', { class: 'reading' }), current = h('span', { class: 'muted small' });
      const preview = h('p', { class: 'small muted', 'aria-live': 'polite' }), warn = h('p', { class: 'note small', hidden: true, text: t('sens.range_warn') });
      const alarm = h('p', { class: 'small errors', hidden: true });
      let live = null, raw = null;  // raw: the input chosen in the form, also before the sensor is saved
      const showPreview = () => {
        const v = raw === null ? null : previewValue(s, raw);
        preview.textContent = raw === null ? t('sens.preview_none') : raw < 3600 ? t('sens.preview_open', { i: fmtNum(raw / 1000, 2) })
          : v === null ? t('sens.preview_scale') : t('sens.preview', { i: fmtNum(raw / 1000, 2), v: fmtValue(v, sensorUnit(s), s.decimals ?? prof.decimals) });
      };
      const zero = h('button', { class: 'btn', disabled: true, text: t('sens.zero'), onclick: () => {
        if (!live || s.min_mbar == null || s.max_mbar == null || !confirm(t('sens.zero_confirm'))) return;
        const off = -Math.round(s.min_mbar + (live.current_ua - 4000) * (s.max_mbar - s.min_mbar) / 16000);
        if (Math.abs(off) > 1000) { toast(t('sens.zero_far'), true); return; }
        s.offset_mbar = off;
        markDirty(); render();
      } });
      updates.push((d) => {
        live = d.sensors.find((x) => x.id === s.id) || null;
        const m = d.modules.find((x) => x.address === s.module), ch = m && m.online && m.channels ? m.channels[s.channel - 1] : null;
        raw = ch && ch.unit === 'uA' ? ch.value : null;
        warn.hidden = !ch || ch.range !== 3;
        zero.disabled = !live || live.state !== 'ok';
        value.textContent = live ? sensorValue(live) : '—';
        current.textContent = live ? [sensorCurrent(live), sensorAge(live)].filter(Boolean).join(' · ') : '';
        alarm.hidden = !live || !live.alarm || live.alarm === 'none';
        if (!alarm.hidden) alarm.textContent = t('alarm.sensor_' + live.alarm);
        if (live) tag(state, sensorDot(live), t('sens.state.' + live.state));
        else tag(state, '', t(S.dirty ? 'rs.mod.unsaved' : s.enabled ? 'rs.mod.waiting' : 'sens.disabled'));
        showPreview();
      });
      const pick = (key, options) => ref(s, key, h('select', { onchange: (e) => { s[key] = Number(e.target.value); markDirty(); render(); } },
        options.map(([v, l, off]) => h('option', { value: v, text: l, selected: s[key] === v, disabled: !!off && s[key] !== v }))));
      const addresses = rs.modules.map((m) => [m.address, t('rs.address_n', { a: m.address }) + ' · ' + m.name]);
      if (!rs.modules.some((m) => m.address === s.module)) addresses.unshift([s.module, t('sens.no_module', { a: s.module })]);
      const inputs = [1, 2, 3, 4, 5, 6, 7, 8].map((n) => {
        const free = channelFree(s.module, n, s);
        return [n, t('rs.input', { n }) + (free ? '' : ' · ' + t('sens.taken')), !free];
      });
      const type = ref(s, 'type', h('select', { onchange: (e) => {
        const p = S.sensorTypes.find((x) => x.type === e.target.value);
        if (s.name === typeName(s.type)) s.name = typeName(p.type);  // a name the user did not change follows the type
        applyType(s, p);
        markDirty(); render();
      } }, S.sensorTypes.map((p) => h('option', { value: p.type, text: typeName(p.type), selected: s.type === p.type }))));
      const num = (key, per, attrs) => bindOpt(s, key, per, showPreview, attrs);
      const own = !prof.unit;
      const alarmField = (key) => bindOpt(s, key, 1, () => {
        // The first limit brings a hysteresis of 2 % of the scale along: without one the noise would raise it again and again.
        if (s.alarm_hysteresis == null && s[k.v4] != null && s[k.v20] != null)
          hyst.value = String(s.alarm_hysteresis = Number((Math.abs(s[k.v20] - s[k.v4]) / k.per / 50).toPrecision(3)));
      });
      const hyst = bindOpt(s, 'alarm_hysteresis', 1, null, { min: 0 });
      const zones = s.zones || [];
      const more = h('details', { open: S.sensOpen && S.sensOpen.has(s.id), ontoggle: (e) => {
        S.sensOpen = S.sensOpen || new Set();
        if (e.target.open) S.sensOpen.add(s.id); else S.sensOpen.delete(s.id);
      } }, h('summary', { text: t('sens.more') }),
        h('div', { class: 'fields' },
          F(U('sens.alarm_low'), alarmField('alarm_low')), F(U('sens.alarm_high'), alarmField('alarm_high')),
          F(U('sens.alarm_hyst'), hyst),
          F(t('sens.filter'), bindOpt(s, 'filter_s', 1, null, { min: 0, max: 600, placeholder: '0' })),
          F(t('sens.max_age'), bindOpt(s, 'max_age_s', 1, null, { min: 2, max: 3600, placeholder: '15' })),
          F(t('sens.decimals'), bindOpt(s, 'decimals', 1, showPreview, { min: 0, max: 4, placeholder: String(prof.decimals) }))),
        h('p', { class: 'muted small', text: t('sens.more_note') }));
      return ref(s, '', h('div', { class: 'sub' },
        h('div', { class: 'row between' }, h('div', { class: 'row' }, value, current), state), alarm,
        h('div', { class: 'fields' }, F(t('rs.name'), bindText(s, 'name', { maxlength: 32 })), F(t('sens.type'), type),
          F(t('sens.module'), pick('module', addresses)), F(t('sens.channel'), pick('channel', inputs)),
          own ? F(t('sens.unit'), bindText(s, 'unit', { maxlength: 16, oninput: (e) => { s.unit = e.target.value; markDirty(); for (const up of relabel) up(); showPreview(); } })) : null,
          F(U('sens.min'), num(k.v4, k.per)), F(U('sens.max'), num(k.v20, k.per)),
          F(U('sens.offset'), num(k.offset, k.per)), bindBool(s, 'enabled', t('rs.mod_enabled'))),
        preview, warn,
        c.zones.length ? ref(s, 'zones', h('fieldset', { class: 'picks' }, h('legend', { text: t('sens.zones') }), c.zones.map((z) => h('label', null,
          h('input', { type: 'checkbox', checked: zones.includes(z.id), onchange: (e) => {
            const set = new Set(s.zones || []);
            if (e.target.checked) set.add(z.id); else set.delete(z.id);
            s.zones = [...set].sort((x, y) => x - y);
            markDirty();
          } }), h('span', { text: z.name }))))) : null,
        more,
        h('div', { class: 'row' }, s.type === 'pressure' ? zero : null,
          h('button', { class: 'btn danger', text: t('sens.remove'), onclick: () => { c.sensors.splice(i, 1); markDirty(); render(); } }))));
    };
    const maxSensors = (S.limits && S.limits.max_sensors) || 8;
    const freeInput = () => {
      for (const m of rs.modules) for (let n = 1; n <= 8; n++) if (channelFree(m.address, n)) return { module: m.address, channel: n };
      return null;
    };
    const addSensor = () => {
      // Above every id in use or just removed, so that a new sensor does not continue the history of another one.
      const used = c.sensors.concat(S.cfg.sensors).map((s) => s.id);
      let id = Math.max(0, ...used) + 1;
      if (id > 999) for (id = 1; used.includes(id);) id++;
      const p = S.sensorTypes.find((x) => x.type === (c.sensors.some((s) => s.type === 'pressure') ? 'soil_moisture' : 'pressure'));
      const s = { id, name: typeName(p.type), enabled: true, ...freeInput() };
      applyType(s, p);
      c.sensors.push(s);
      markDirty(); render();
    };
    const sensors = h('section', { class: 'card' },
      h('div', { class: 'row between' }, h('h2', { text: t('sens.title') }),
        h('button', { class: 'btn', disabled: !freeInput() || c.sensors.length >= maxSensors, text: t('sens.add'), onclick: addSensor })),
      c.sensors.length ? c.sensors.map(sensorBox) : h('p', { class: 'muted', text: t(rs.modules.length ? 'sens.none' : 'sens.need_module') }),
      c.sensors.length >= maxSensors ? h('p', { class: 'muted small', text: t('sens.limit', { n: maxSensors }) }) : null,
      h('p', { class: 'muted small', text: t('sens.wiring') }));

    const wiring = h('section', { class: 'card' }, h('h2', { text: t('rs.wiring') }),
      h('ol', { class: 'steps' }, [1, 2, 3, 4, 5].map((n) => h('li', { text: t('rs.wiring.' + n) }))));

    main.append(h('div', { class: 'card' }, h('div', { class: 'row' }, saveButtons(), dirtyEl), cfgErrorBox()),
      h('div', { class: 'grid two' }, bus, scan), modules, sensors, wiring);

    const gen = S.rsGen = (S.rsGen || 0) + 1;
    const apply = () => { if (S.rsLive) for (const u of updates) u(S.rsLive); };
    const refresh = async () => {
      const r = await api('GET', 'rs485');
      if (gen !== S.rsGen) return false;
      if (r.ok) { S.rsLive = r.data; apply(); }
      else if (r.status === 501) tag(busTag, 'bad', errText(r));
      return true;
    };
    const loop = async () => {
      if (gen !== S.rsGen || S.tab !== 'rs485' || !S.token) return;
      if (!document.hidden && !(await refresh())) return;
      setTimeout(loop, S.rsLive && S.rsLive.scan.state === 'running' ? 1000 : 2000);
    };
    apply();  // the last answer, so a rebuilt form does not flash empty
    loop();
  }

  // ---------------------------------------------------------------- system
  // Only the current subpage is built: the tokens and diagnostics cards fetch from the device when built.
  function viewSystem(main) {
    const general = () => {
      const cur = h('input', { type: 'password', autocomplete: 'current-password', maxlength: 256 });
      const nw = h('input', { type: 'password', autocomplete: 'new-password', maxlength: 64 });
      const langSel = h('select', { onchange: (e) => { S.lang = e.target.value; localStorage.setItem('gc_lang', S.lang); render(); } },
        [['pl', 'Polski'], ['en', 'English']].map(([v, l]) => h('option', { value: v, text: l, selected: S.lang === v })));
      return h('div', { class: 'grid' },
        h('section', { class: 'card' }, h('h2', { text: t('sys.lang') }), langSel),
        h('section', { class: 'card' }, h('h2', { text: t('sys.password') }),
          F(t('sys.current'), cur), F(t('sys.new'), nw),
          h('div', { class: 'row' }, h('button', { class: 'btn', text: t('sys.change'), onclick: async () => {
            const r = await api('POST', 'auth/password', { current: cur.value, new: nw.value });
            cur.value = ''; nw.value = '';
            if (r.ok) { setToken(r.data.token); toast(t('sys.changed')); } else toast(errText(r), true);
          } }), h('button', { class: 'btn', text: t('logout'), onclick: async () => { await api('POST', 'auth/logout', {}); setToken(''); render(); } }))));
    };
    const diag = () => {
      const pre = h('pre');
      const copy = h('button', { class: 'btn', disabled: true, text: t('sys.copy_all'), onclick: async () => {
        if (await copyText(pre.textContent)) toast(t('sys.copied')); else toast(t('sys.copy_failed'), true);
      } });
      const load = async () => {
        const r = await api('GET', 'diagnostics');
        pre.textContent = JSON.stringify(r.data, null, 2);
        copy.disabled = !r.ok;
      };
      load();
      return [
        h('section', { class: 'card' }, h('h2', { text: t('sys.signals') }), h('p', { class: 'muted small', text: t('sys.signals_note') }),
          h('div', { class: 'row' }, h('button', { class: 'btn', text: t('sys.signals_test'), onclick: () => cmd('POST', 'signals/test', {}, t('sys.signals_started')) }))),
        S.info && S.info.device.simulated ? simPanel() : null,
        S.info && (S.info.caps || []).includes('bench_i2c_fault') ? benchPanel() : null,
        h('section', { class: 'card' }, h('div', { class: 'row between' }, h('h2', { text: t('sys.diag') }),
          h('div', { class: 'row' }, copy, h('button', { class: 'btn', text: t('sys.refresh'), onclick: load }))), pre)];
    };
    const pages = { general, usage: usagePanel, tokens: tokensPanel, ota: otaPanel, diag };
    main.append(subTabs('system'), ...[(pages[S.sub.system] || general)()].flat().filter(Boolean));
  }

  // Usage counters (ADR-043): what the firmware switched (switch-ons, ON time), not a measurement of the contacts.
  // Zeroing needs the local password session (the device refuses API tokens).
  function usagePanel() {
    const body = h('div');
    const hours = (s) => (s < 3600 ? fmtDur(s) : (s / 3600).toFixed(1) + ' h');
    const num = (v) => h('td', { class: 'num', text: v });
    const reset = (what, payload) => h('button', { class: 'btn', text: t('usage.reset'), onclick: async () => {
      if (!confirm(t('usage.reset_confirm', { what }))) return;
      const r = await cmd('POST', 'usage/reset', payload, t('usage.reset_done'));
      if (r.ok) load();
    } });
    const table = (cols, rows) => h('div', { class: 'scroll-x' }, h('table', null,
      h('thead', null, h('tr', null, cols.map(([k, cls]) => h('th', { class: cls || null, text: k ? t(k) : '' })))), h('tbody', null, rows)));
    const load = async () => {
      const r = await api('GET', 'usage');
      clear(body);
      if (!r.ok) { body.append(h('p', { class: 'errors', text: errText(r) })); return; }
      const u = r.data;
      // Name cell: the name, then "since" (and what a relay drives) in a second, smaller line: four columns fit a phone.
      const nameCell = (name, extra) => h('td', null, h('div', { text: name }), h('div', { class: 'small muted', text: extra }));
      const sinceTxt = (utc) => t('usage.since') + ' ' + fmtDate(utc);
      const valves = u.zones.map((z) => {
        const name = z.configured ? z.name : t('usage.deleted', { id: z.zone_id });
        return h('tr', null, nameCell(name, sinceTxt(z.since_utc)), num(String(z.count)), num(hours(z.on_s)),
          h('td', { class: 'num' }, z.count || z.on_s ? reset(name, { target: 'zone', zone_id: z.zone_id }) : null));
      });
      if (u.master) {
        valves.push(h('tr', null, nameCell(t('usage.master'), sinceTxt(u.master.since_utc)), num(String(u.master.count)),
          num(hours(u.master.on_s)),
          h('td', { class: 'num' }, u.master.count || u.master.on_s ? reset(t('usage.master'), { target: 'master' }) : null)));
      }
      const zoneName = (id) => { const z = S.cfg && S.cfg.zones.find((x) => x.id === id); return z ? z.name : '#' + id; };
      const relays = u.outputs.map((o) => h('tr', null,
        nameCell(o.ref + (o.on ? ' · ' + t('usage.on_now') : ''), [o.role === 'zone' ? zoneName(o.zone_id) : t('role.' + o.role),
          o.count || o.on_s ? sinceTxt(o.since_utc) : ''].filter((x) => x && x !== '—').join(' · ')),
        num(String(o.count)), num(hours(o.on_s)),
        h('td', { class: 'num' }, o.count || o.on_s ? reset(o.ref, { target: 'output', ref: o.ref }) : null)));
      body.append(h('h3', { text: t('usage.valves') }),
        valves.length ? table([['usage.name'], ['usage.opens', 'num'], ['usage.on_time', 'num'], ['']], valves)
          : h('p', { class: 'muted', text: t('dash.none') }),
        h('h3', { text: t('usage.relays') }),
        table([['usage.output'], ['usage.switches', 'num'], ['usage.on_time', 'num'], ['']], relays));
      if (!u.persistent) body.append(h('p', { class: 'errors', text: t('usage.not_persistent') }));
    };
    load();
    return h('section', { class: 'card' },
      h('div', { class: 'row between' }, h('h2', { text: t('usage.title') }), h('div', { class: 'row' },
        h('button', { class: 'btn', text: t('sys.refresh'), onclick: load }),
        h('button', { class: 'btn danger', text: t('usage.reset_all'), onclick: async () => {
          if (!confirm(t('usage.reset_confirm', { what: t('usage.all') }))) return;
          const r = await cmd('POST', 'usage/reset', { target: 'all' }, t('usage.reset_done'));
          if (r.ok) load();
        } }))),
      h('p', { class: 'muted small', text: t('usage.note') }), body);
  }

  // Firmware update (docs/API.md "Aktualizacja firmware"): local session only, disarmed controller. The browser
  // cannot hash over plain HTTP (no crypto.subtle), so the SHA-256 from SHA256SUMS is optional and pasted by hand.
  function otaPanel() {
    const file = h('input', { type: 'file', accept: '.bin,application/octet-stream' });
    const sha = h('input', { type: 'text', maxlength: 64, placeholder: 'SHA-256', pattern: '[0-9a-fA-F]{64}', spellcheck: false });
    const out = h('p', { class: 'muted' });
    const btn = h('button', { class: 'btn', text: t('sys.ota_send') });
    const waitRestart = async (oldBoot) => {
      for (let i = 0; i < 60; i++) {
        await new Promise((r) => setTimeout(r, 2000));
        const r = await api('GET', 'info');
        if (r.ok && r.data.boot_id && r.data.boot_id !== oldBoot) {
          out.textContent = t('sys.ota_back', { version: r.data.device.fw_version });
          return;
        }
      }
      out.textContent = t('sys.ota_lost');
    };
    btn.onclick = () => {
      const f = file.files && file.files[0];
      if (!f) { toast(t('sys.ota_pick'), true); return; }
      if (S.status && S.status.armed) { toast(t('err.must_disarm'), true); return; }
      const want = sha.value.trim();
      if (want && !/^[0-9a-fA-F]{64}$/.test(want)) { toast(t('sys.ota_sha_bad'), true); return; }
      const oldBoot = S.info && S.info.boot_id;
      const x = new XMLHttpRequest();
      x.open('POST', '/api/v1/ota');
      x.setRequestHeader('Authorization', 'Bearer ' + S.token);
      x.setRequestHeader('Content-Type', 'application/octet-stream');
      if (want) x.setRequestHeader('X-Image-SHA256', want.toLowerCase());
      x.upload.onprogress = (e) => { if (e.lengthComputable) out.textContent = t('sys.ota_progress', { pct: Math.floor(100 * e.loaded / e.total) }); };
      x.onload = () => {
        let d = {};
        try { d = JSON.parse(x.responseText); } catch (e) { d = {}; }
        btn.disabled = false;
        if (x.status !== 200) { out.textContent = ''; toast(errText({ status: x.status, data: d }), true); return; }
        if (!d.restarting) { out.textContent = t('sys.ota_sim', { version: d.version }); return; }
        out.textContent = t('sys.ota_done', { version: d.version });
        waitRestart(oldBoot);
      };
      x.onerror = () => { btn.disabled = false; out.textContent = ''; toast(t('err.network'), true); };
      btn.disabled = true;
      out.textContent = t('sys.ota_progress', { pct: 0 });
      x.send(f);
    };
    return h('section', { class: 'card' }, h('h2', { text: t('sys.ota') }), h('p', { class: 'muted', text: t('sys.ota_help') }),
      F(t('sys.ota_file'), file), F(t('sys.ota_sha'), sha), h('div', { class: 'row' }, btn), out);
  }

  // API tokens for GardenControl Server (docs/PROTOCOL.md). The plain token is shown once, never stored here.
  function tokensPanel() {
    const list = h('div');
    const out = h('div');
    const name = h('input', { type: 'text', maxlength: 32, value: 'server', pattern: '[A-Za-z0-9 _.\\-]{1,32}' });
    const fw = h('input', { type: 'checkbox' });
    const load = async () => {
      const r = await api('GET', 'auth/tokens');
      clear(list);
      if (!r.ok) { list.append(h('p', { class: 'muted', text: errText(r) })); return; }
      if (!r.data.tokens.length) list.append(h('p', { class: 'muted', text: t('sys.tokens_none') }));
      for (const tk of r.data.tokens) {
        list.append(h('div', { class: 'row between' },
          h('span', { text: '#' + tk.id + ' ' + tk.name + (tk.created_utc ? ' · ' + fmtTime(tk.created_utc) : '') + (tk.firmware ? ' · ' + t('sys.token_fw_short') : '') }),
          h('button', { class: 'btn', text: t('sys.token_revoke'), onclick: async () => {
            const x = await api('POST', 'auth/tokens/' + tk.id + '/revoke', {});
            if (x.ok) { clear(out); load(); } else toast(errText(x), true);
          } })));
      }
    };
    const create = async () => {
      const r = await api('POST', 'auth/tokens', { name: name.value, firmware: fw.checked });
      fw.checked = false;
      if (!r.ok) { toast(errText(r), true); return; }
      const field = h('input', { type: 'text', readonly: true, value: r.data.token, onfocus: (e) => e.target.select() });
      clear(out).append(F(t('sys.token_created'), field));
      field.focus();
      load();
    };
    load();
    return h('section', { class: 'card' }, h('h2', { text: t('sys.tokens') }),
      h('p', { class: 'muted', text: t('sys.tokens_help') }), list,
      F(t('sys.token_name'), name), h('div', { class: 'row' }, h('label', { class: 'cb' }, fw, t('sys.token_fw'))),
      h('p', { class: 'muted small', text: t('sys.token_fw_help') }),
      h('div', { class: 'row' }, h('button', { class: 'btn', text: t('sys.token_create'), onclick: create })), out);
  }

  // Simulator-only controls (rendered only when the device reports simulated=true).
  // Bench test image only (ADR-036, caps "bench_i2c_fault"): relay expander I2C fault for HIL-07/24/25.
  function benchPanel() {
    const dur = h('input', { type: 'number', min: 1, max: 60, value: '10' });
    return h('section', { class: 'card' }, h('h2', { text: t('sys.bench_title') }),
      h('p', { class: 'errors', text: t('sys.bench_note') }),
      h('div', { class: 'row end' }, F(t('sys.bench_duration'), dur),
        h('button', { class: 'btn danger', text: t('sys.bench_run'), onclick: () => {
          const s = Math.round(Number(dur.value));
          if (!(s >= 1 && s <= 60)) { toast(t('sys.bench_range'), true); return; }
          if (!confirm(t('sys.bench_confirm'))) return;
          cmd('POST', 'bench/i2c_fault', { duration_ms: s * 1000 }, t('sys.bench_started'));
        } })));
  }

  function simPanel() {
    const box = h('section', { class: 'card' }, h('h2', { text: t('sys.sim') }));
    const out = h('pre');
    const call = async (path, body) => { const r = await api('POST', 'sim/' + path, body); out.textContent = JSON.stringify(r.data, null, 2); poll(); };
    const ch = h('input', { type: 'number', min: 1, max: 32, value: '1' });
    const di = h('input', { type: 'number', min: 1, max: 16, value: '1' });
    const hours = h('input', { type: 'number', step: 'any', value: '1' });
    box.append(h('div', { class: 'row' }, 'DI', di,
      h('button', { class: 'btn', text: 'DI on', onclick: () => call('input', { channel: +di.value, active: true }) }),
      h('button', { class: 'btn', text: 'DI off', onclick: () => call('input', { channel: +di.value, active: false }) })),
    h('div', { class: 'row' }, 'OUT', ch,
      h('button', { class: 'btn', text: 'fail writes', onclick: () => call('fault', { channel: +ch.value, fault: 'write' }) }),
      h('button', { class: 'btn', text: 'stuck on', onclick: () => call('fault', { channel: +ch.value, fault: 'stick' }) }),
      h('button', { class: 'btn', text: 'clear faults', onclick: () => call('fault', { fault: 'clear' }) })),
    h('div', { class: 'row' }, 'h', hours,
      h('button', { class: 'btn', text: 'time +', onclick: () => call('time', { advance_s: Math.round(+hours.value * 3600) }) }),
      h('button', { class: 'btn', text: 'time invalid', onclick: () => call('time', { valid: false }) }),
      h('button', { class: 'btn', text: 'time valid', onclick: () => call('time', { valid: true }) }),
      h('button', { class: 'btn', text: 'reboot', onclick: () => call('reboot', {}) })), out);
    return box;
  }

  // ---------------------------------------------------------------- shell
  const TABS = ['dash', 'zones', 'programs', 'history', 'rs485', 'config', 'system'];
  const viewKey = () => (SUBPAGES[S.tab] ? S.tab + '/' + S.sub[S.tab] : S.tab);
  function render() {
    S.updaters = [];
    // Re-rendering the same view (add zone, remove step, ...) rebuilds it: keep the scroll position instead of
    // letting the briefly empty page jump to the top. A new tab or configuration subpage starts at the top.
    const keepY = S.renderedTab === viewKey() && S.token ? window.scrollY : 0;
    header();
    const main = clear($('view'));
    const nav = $('tabs');
    if (!S.token) { nav.hidden = true; viewLogin(main); return; }
    nav.hidden = false;
    clear(nav);
    for (const tab of TABS) {
      nav.append(h('button', { type: 'button', class: S.tab === tab ? 'active' : '', 'aria-current': S.tab === tab ? 'page' : null, onclick: () => {
        if (EDIT_TABS.includes(S.tab) && !EDIT_TABS.includes(tab) && S.dirty && !confirm(t('cfg.unsaved') + '?')) return;
        S.tab = tab; location.hash = viewKey(); render();
      } }, ico(tab), t('tab.' + tab)));
    }
    main.append(h('h1', { text: t('tab.' + S.tab) }));
    ({ dash: viewDash, zones: viewZones, programs: viewPrograms, history: viewHistory, rs485: viewRs485, config: viewConfig, system: viewSystem }[S.tab] || viewDash)(main);
    if (EDIT_TABS.includes(S.tab)) markErrors();
    for (const u of S.updaters) u();
    S.renderedTab = viewKey();
    window.scrollTo(0, keepY);
  }

  async function boot() {
    const r = await api('GET', 'info');
    S.info = r.ok ? r.data : null;
    if (S.info && !localStorage.getItem('gc_lang') && S.info.language) S.lang = S.info.language;
    if (S.token) {
      await loadConfig();
      startPolling();
    }
    render();
  }

  $('logo').append(ico('logo'));
  $('stop-all').addEventListener('click', stopAll);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) poll(); });
  window.addEventListener('beforeunload', (e) => { if (S.dirty) { e.preventDefault(); e.returnValue = ''; } });
  const [hashTab, hashSub] = location.hash.replace('#', '').split('/');  // "#programs", "#config/inputs"
  if (TABS.includes(hashTab)) S.tab = hashTab;
  // Keys come from SUBPAGES, never from the URL: "#constructor/x" must not reach Object.prototype.
  for (const tab of Object.keys(SUBPAGES)) if (tab === hashTab && SUBPAGES[tab].includes(hashSub)) S.sub[tab] = hashSub;
  boot();
})();
