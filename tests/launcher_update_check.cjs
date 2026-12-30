// Clicks the update button of a real launcher and waits for the published version.
const { chromium } = require("playwright-core");
const { spawn, execSync } = require("node:child_process");
const { createHash } = require("node:crypto");
const fs = require("node:fs"), path = require("node:path");
const root = fs.mkdtempSync(path.join(process.env.RUNNER_TEMP, "install-"));
const client = path.join(root, "breachline.exe");
const hash = () => createHash("sha256").update(fs.readFileSync(client)).digest("hex");
const wait = (ms) => new Promise((done) => setTimeout(done, ms));
(async () => {
  fs.copyFileSync("build/bin/x64/Release/breachline.exe", client);
  const before = hash();
  spawn(client, [], { cwd: root, detached: true, stdio: "ignore",
    env: { ...process.env, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS: "--remote-debugging-port=9222" } }).unref();
  let page;
  for (let i = 0; i < 60 && !page; i++) {
    await wait(1000);
    try {
      const browser = await chromium.connectOverCDP("http://127.0.0.1:9222");
      page = browser.contexts()[0].pages()[0];
    } catch {}
  }
  if (!page) throw new Error("no launcher page");
  page.setDefaultTimeout(30000);
  await page.locator("dialog button").last().click();
  await page.locator(".rail-update").waitFor();
  console.log("button:", await page.locator(".rail-update").innerText());
  await page.screenshot({ path: "update-button.png" });
  await page.locator(".rail-update").click();
  for (let i = 0; i < 90 && fs.existsSync(client) && hash() === before; i++) {
    await wait(1000);
    try { console.log("dialog:", (await page.locator("dialog").innerText({ timeout: 500 })).replace(/\n+/g, " | ")); } catch {}
  }
  await wait(12000);
  const after = hash();
  console.log("before", before, "\nafter ", after);
  const running = execSync('powershell -NoProfile -Command "Get-Process breachline | ForEach-Object { $_.Id.ToString() + \' \' + $_.Path + \' \' + $_.MainWindowTitle }"').toString();
  console.log("running:\n" + running);
  console.log("files:", fs.readdirSync(root).join(", "));
  if (after === before || !running.includes("breachline.exe")) throw new Error("not updated or not restarted");
  process.exit(0);
})().catch((error) => { console.error(error); process.exit(1); });
