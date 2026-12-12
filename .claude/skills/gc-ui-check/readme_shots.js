// README screenshots from the demo environment (demo_env.py on 127.0.0.1:18088). Run with
// browser_run_code_unsafe {filename: ".claude/skills/gc-ui-check/readme_shots.js"}; writes
// .playwright-mcp/readme/server-{dashboard,device,stats,mobile-dark}.png and returns console errors.
// Desktop shots use a viewport as tall as the page so the sticky sidebar reaches the bottom.
async (page) => {
  const base = 'http://127.0.0.1:18088';
  const errors = [];
  page.on('console', (m) => { if (m.type() === 'error' && !/401/.test(m.text())) errors.push(m.text().slice(0, 160)); });  // 401: auth/me before login
  await page.emulateMedia({ colorScheme: 'light' });
  await page.setViewportSize({ width: 1280, height: 800 });
  await page.goto(base + '/');
  await page.waitForTimeout(1500);
  if (await page.getByRole('textbox', { name: 'Użytkownik' }).count()) {
    await page.getByRole('textbox', { name: 'Użytkownik' }).fill('admin');
    await page.getByRole('textbox', { name: 'Hasło' }).fill('demo-admin-password');
    await page.keyboard.press('Enter');
    await page.waitForTimeout(2500);
  }
  await page.evaluate(() => localStorage.setItem('gc-theme', 'light'));
  const shot = async (path, name) => {
    await page.setViewportSize({ width: 1280, height: 800 });
    await page.goto(base + path);
    await page.waitForTimeout(2200);
    const h = await page.evaluate(() => document.documentElement.scrollHeight);
    await page.setViewportSize({ width: 1280, height: h });
    await page.waitForTimeout(900);
    await page.screenshot({ path: `.playwright-mcp/readme/${name}.png` });
  };
  await shot('/', 'server-dashboard');
  await shot('/devices/gc-simdemo2', 'server-device');
  await shot('/stats', 'server-stats');
  await page.evaluate(() => localStorage.setItem('gc-theme', 'dark'));
  await page.setViewportSize({ width: 390, height: 844 });
  await page.goto(base + '/');
  await page.waitForTimeout(2500);
  await page.screenshot({ path: '.playwright-mcp/readme/server-mobile-dark.png' });
  await page.evaluate(() => localStorage.setItem('gc-theme', 'light'));
  await page.setViewportSize({ width: 1366, height: 860 });
  const fontErrors = await page.evaluate(() => [...document.fonts].filter((f) => f.status === 'error').length);
  return { errors, fontErrors };
}
