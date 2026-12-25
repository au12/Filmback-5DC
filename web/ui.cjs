/* Uses the Film Lab like a person does, in a real browser, at the size of a
 * desk and of a phone.
 *     node web/ui.cjs SITE PHOTO...              checks
 *     node web/ui.cjs SITE PHOTO... --shots DIR  pictures for the docs
 * Needs playwright; exits with 77 if there is none.
 * GPL-2.0-or-later. Part of Filmback. */
const http = require("http"), fs = require("fs"), path = require("path"), os = require("os");
let chromium; try { ({ chromium } = require(process.env.PLAYWRIGHT || "playwright")); } catch { process.exit(77); }
const args = process.argv.slice(2), k = args.indexOf("--shots"), shots = k < 0 ? null : args.splice(k, 2)[1], [site, ...files] = args;
const types = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".wasm": "application/wasm", ".jpg": "image/jpeg", ".png": "image/png", ".svg": "image/svg+xml", ".woff2": "font/woff2" };
const server = http.createServer((q, r) => { const f = decodeURIComponent(q.url.split("?")[0]).replace(/\/$/, "/index.html"); fs.readFile(site + f, (e, b) => { r.writeHead(e ? 404 : 200, { "content-type": types[path.extname(f)] || "text/plain" }); r.end(b); }); });
let bad = 0; const check = (ok, name, more = "") => { if (!ok) { bad++; console.log("  FAILED:", name, more); } };
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "fbui-"));

(async () => {
  await new Promise((y) => server.listen(0, y));
  const browser = await chromium.launch({ args: ["--no-sandbox"] }), wrong = [];
  const open = async (width, height, more = {}) => {
    const p = await (await browser.newContext({ viewport: { width, height }, acceptDownloads: true, ...more })).newPage();
    p.on("pageerror", (e) => wrong.push(e.message)); p.on("console", (m) => m.type() === "error" && wrong.push(m.text()));
    await p.goto(`http://localhost:${server.address().port}/`); await p.waitForSelector("body.ready", { timeout: 60000 }); return p;
  };
  const color = (p, n) => p.evaluate((i) => { const c = document.querySelectorAll(".cell canvas")[i], d = c.getContext("2d").getImageData(0, 0, c.width, c.height).data; let s = 0; for (let j = 0; j < d.length; j += 4) s += Math.abs(d[j] - d[j + 2]); return s / (d.length / 4); }, n);
  const text = (p, s) => p.locator(s).textContent(), film = (p, n) => p.locator(".roll", { hasText: n }).click(), settle = (p, ms = 400) => p.waitForTimeout(ms);
  const ready = (p) => p.waitForFunction(() => { const c = [...document.querySelectorAll(".sheet .cell canvas")]; return c.length && c.every((x) => x.getContext("2d").getImageData(x.width / 2, x.height / 2, 1, 1).data[3]) && !document.querySelector(".busy.on"); }, null, { timeout: 60000 });
  const saved = async (p, press) => { const [d] = await Promise.all([p.waitForEvent("download", { timeout: 120000 }), press()]); const to = path.join(tmp, d.suggestedFilename()); await d.saveAs(to); return to; };

  if (shots) {
    let p = await open(1440, 1000); await p.setInputFiles("#pick", files); await ready(p); await film(p, "Tri-X"); await film(p, "Portra 400");
    const cells = p.locator(".cell"); await cells.nth(3).click(); await settle(p); for (let i = 0; i < 3; i++) await p.click("#lighter");
    await cells.nth(6).click(); await settle(p); await p.click("#skip"); await cells.nth(1).click(); await p.click("#settings .d1"); await settle(p, 1500);
    await p.evaluate(() => scrollTo(0, 0)); await p.evaluate(() => { document.activeElement.blur(); }); await p.screenshot({ path: shots + "/lab-desktop.jpg", quality: 88, type: "jpeg" });
    p = await open(1440, 1000); await film(p, "CineStill"); await p.click("#mode-make"); await p.locator("#tabs button").nth(3).click(); await p.locator(".cell").nth(4).click(); await settle(p, 1800); await p.evaluate(() => scrollTo(0, 0)); await p.screenshot({ path: shots + "/lab-make.jpg", quality: 88, type: "jpeg" });
    p = await open(390, 844, { deviceScaleFactor: 2, isMobile: true, hasTouch: true }); await film(p, "Gold"); await settle(p, 1500); await p.evaluate(() => scrollTo(0, 0)); await p.screenshot({ path: shots + "/lab-phone.jpg", quality: 85, type: "jpeg" });
    await browser.close(); server.close(); return;
  }

  let p = await open(1300, 950);
  check(await text(p, "#who") === "Cat" && await p.locator(".cell").count() === 6, "the samples are there, the cat first");
  check(await color(p, 0) > 8, "in color"); await film(p, "HP5"); await settle(p); check(await color(p, 0) < 1, "and gray on black and white film, the small ones too", await color(p, 0));
  let one = await saved(p, () => p.click("#print-go")); check(/Cat HP5 Plus 400\.jpg$/.test(one) && fs.statSync(one).size > 100000, "one click saves a print", one);
  check(await p.locator("#print-one").isHidden() && await p.locator("#skip").isHidden(), "nothing about rolls as long as there is none");

  await p.setInputFiles("#pick", files); await ready(p);
  const n = files.length; check(await text(p, "#print-go") === `Develop ${n} photos`, "all of them are on the contact sheet", await text(p, "#print-go"));
  await p.locator(".cell").nth(1).click(); await settle(p); await p.click("#skip"); check(await text(p, "#print-go") === `Develop ${n - 1} photo${n > 2 ? "s" : ""}`, "one is left out");
  await p.locator(".cell").nth(0).click(); await settle(p); await p.keyboard.press("+"); await p.keyboard.press("+"); check(/\u2154/.test(await text(p, ".cell .mark >> nth=0")), "keys make it lighter"); await p.keyboard.press("ArrowRight"); await settle(p); check((await p.locator(".cell.on .no").textContent()) === "2", "and go to the next one");
  await film(p, "Gold 200"); await settle(p, 600); check(await color(p, 0) > 4, "another film, all of them change");
  one = await saved(p, () => p.click("#print-go")); check(/Gold 200\.zip$/.test(one), "a whole roll in a zip", one);
  await settle(p); check((await text(p, "#result")).startsWith(`${n - 1} print`), "and it says so", await text(p, "#result")); fs.copyFileSync(one, site + "/../roll.zip");
  check(await p.locator(".cell.done").count() === n - 1, "the ones that are done are ticked");
  await p.click("#clear"); await settle(p); check(await text(p, "#who") === "Cat", "and back to the samples");

  await p.click("#mode-make"); await p.fill("#name", "My own"); await settle(p, 500); const own = await saved(p, () => p.click("#save")), r = fs.readFileSync(own, "utf8");
  check(/MYOWN\.FLM$/.test(own) && /NAME +My own/.test(r) && !/WORDS/.test(r), "a film of your own", r.slice(0, 300));
  for (let i = 0; i < 4; i++) { await p.locator("#tabs button").nth(i).click(); await settle(p, 150); }
  await p.click("#dice"); await settle(p, 500); await p.click("#undo"); check(await p.inputValue("#name") === "My own", "undo");

  p = await open(390, 800, { deviceScaleFactor: 2, isMobile: true, hasTouch: true });
  for (const b of ["#mode-develop", "#mode-make"]) { await p.click(b); await settle(p); check(await p.evaluate(() => document.documentElement.scrollWidth) === 390, "nothing hangs over the edge of a phone", b); }
  check(!wrong.length, "no mistakes on the way", wrong.join("\n"));
  await browser.close(); server.close(); process.exit(bad ? 1 : 0);
})().catch((e) => { console.log(e.message); process.exit(1); });
