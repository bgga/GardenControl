// Server UI audit on the CURRENT origin (log in first, e.g. on the Vite dev server or demo_env.py):
// every page at 390 px must have scrollWidth == 390 (no sideways scroll), no console errors, no failed fonts.
// Run with browser_run_code_unsafe {filename: ".claude/skills/gc-ui-check/ui_audit.js"}.
async (page) => {
  const base = new URL(page.url()).origin;
  const errors = [];
  page.on('console', (m) => { if (m.type() === 'error' && !/401|auth\/me/.test(m.text())) errors.push(m.text().slice(0, 160)); });
  const pages = ['/', '/devices', '/alarms', '/history', '/stats', '/calendar', '/map', '/settings'];
  const devLink = await page.evaluate(async () => {
    const r = await fetch('/api/devices', { credentials: 'include' }).catch(() => null);
    const j = r && r.ok ? await r.json() : null;
    const d = j && (j.devices || j)[0];
    return d && d.device_id ? '/devices/' + d.device_id : null;
  });
  if (devLink) pages.push(devLink);
  await page.setViewportSize({ width: 390, height: 844 });
  const overflow = {};
  for (const p of pages) {
    await page.goto(base + p);
    await page.waitForTimeout(1200);
    const w = await page.evaluate(() => document.documentElement.scrollWidth);
    if (w !== 390) overflow[p] = w;
  }
  const fontErrors = await page.evaluate(() => [...document.fonts].filter((f) => f.status === 'error').length);
  await page.setViewportSize({ width: 1366, height: 860 });
  return { checked: pages.length, overflow, errors, fontErrors };
}
