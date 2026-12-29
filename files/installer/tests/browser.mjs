// The installer in a real browser without a window, opened from the disk as a player opens it, with a disc image and a real drive:
//
//     node installer/tests/browser.mjs <the installer> <disc image> <the disc's maps> <a drive's folder>
//
// (with Playwright where Node finds it, as port/web/tests/smoke.mjs). <the installer> is the file that installer/make.py makes, <the disc's maps> the folder with the image's .map files and loading.tga, and the drive a
// mounted FAT32 volume with room for them, which gets the folder Halo 360 FPS.
// The browser gets the drive as if it had been dropped on the page, and a profile that lets pages write, for nobody can press the buttons of the browser's own window for choosing a drive: that window is the one part that
// this test leaves out.

import assert from 'node:assert';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createRequire } from 'node:module';
import { pathToFileURL } from 'node:url';

const { chromium } = createRequire(import.meta.url)('playwright');
const [installer, image, maps, drive] = process.argv.slice(2).map((name) => path.resolve(name));
const LONGEST = 240000;
// (the save that the test puts there, and what macOS puts beside it)
const OURS = /^(saves\/|\._saves$)/;
const FOLDER = 'Halo 360 FPS';
const halo = path.join(drive, FOLDER);

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), 'halo-installer-'));
fs.mkdirSync(path.join(scratch, 'profile/Default'), { recursive: true });
fs.writeFileSync(path.join(scratch, 'profile/Default/Preferences'), JSON.stringify({ profile: { default_content_setting_values: { file_system_write_guard: 1 } } }));
const browser = await chromium.launchPersistentContext(path.join(scratch, 'profile'), { channel: 'chromium' });
const asked = [];
browser.on('request', (request) => asked.push(request.url()));

function sum(file) {
  const hash = crypto.createHash('sha256');
  const buffer = Buffer.alloc(1 << 22);
  const open = fs.openSync(file);
  for (let count; (count = fs.readSync(open, buffer)); ) hash.update(buffer.subarray(0, count));
  fs.closeSync(open);
  return hash.digest('hex');
}

// what the folder has to hold: the disc's files as they are, and ours
const names = fs.readdirSync(maps).filter((name) => /\.map$|^loading\.tga$/.test(name));
const wanted = Object.fromEntries(names.map((name) => [`maps/${name}`, sum(path.join(maps, name))]));
for (const [, name, sha256] of fs.readFileSync(installer, 'utf8').matchAll(/class="program" data-name="([\w.]+)" data-size="\d+" data-sha256="(\w{64})"/g)) wanted[name] = sha256;
assert.ok(wanted['default.xex'] && wanted['halo_shaders.bin'] && wanted.nxeart);

function assertOnDrive() {
  const found = fs.readdirSync(halo, { recursive: true }).map(String).filter((name) => fs.statSync(path.join(halo, name)).isFile() && !OURS.test(name)).sort();
  assert.deepStrictEqual(found, Object.keys(wanted).sort());
  for (const name of found) assert.strictEqual(sum(path.join(halo, name)), wanted[name], `${name} is another`);
}

// the screens that can be seen: always one
const screens = (page) => page.evaluate(() => [...document.querySelectorAll('.screen')].filter((screen) => screen.checkVisibility()).map((screen) => screen.id));
const focused = (page) => page.evaluate(() => document.activeElement.id || document.activeElement.textContent);

async function press(page, button, next) {
  await page.getByRole('button', { name: button, exact: true }).click();
  assert.deepStrictEqual(await screens(page), [next], `${button} leads elsewhere`);
}

async function open(before) {
  const page = await browser.newPage();
  page.setDefaultTimeout(20000);
  const said = [];
  page.on('console', (message) => said.push(message.text()));
  page.on('pageerror', (error) => said.push(String(error)));
  if (before) await page.addInitScript(before);
  await page.goto(pathToFileURL(installer).href);
  assert.deepStrictEqual(await screens(page), ['start']);
  for (const [button, next] of [['BEGIN', 'unlocked'], ['Yes', 'dashboard'], ['Yes', 'disc']]) await press(page, button, next);
  await page.setInputFiles('#disc-file', image);
  await page.locator('#drive').waitFor();
  assert.deepStrictEqual(await screens(page), ['drive']);
  assert.ok((await page.locator('#disc-found').textContent()).startsWith(`This is it: ${names.length - 1} maps`));
  return { page, said };
}

// from here on the page gets this folder when it asks for a drive
async function give(page, folder) {
  await page.evaluate(() => document.addEventListener('drop', (event) => {
    event.preventDefault();
    event.stopImmediatePropagation();
    const given = event.dataTransfer.items[0].getAsFileSystemHandle();
    window.showDirectoryPicker = async () => given;
  }, { capture: true, once: true }));
  const devtools = await browser.newCDPSession(page);
  for (const type of ['dragEnter', 'dragOver', 'drop']) {
    await devtools.send('Input.dispatchDragEvent', { type, x: 300, y: 300, data: { items: [], files: [folder], dragOperationsMask: 1 } });
  }
}

// what the page says when it has finished; a failure ends the test at once
async function finished(page) {
  const words = await (await page.waitForFunction(() => (!byId('failed').hidden ? `FAILED: ${byId('drive-problem').textContent}` : !byId('done').hidden && byId('made-words').textContent),
    null, { timeout: LONGEST })).jsonValue();
  assert.ok(!words.startsWith('FAILED'), words);
  return words;
}

async function again(page) {
  assert.deepStrictEqual(await screens(page), ['done']);
  await page.getByRole('button', { name: 'Make another USB drive' }).click();
}

const seconds = (since) => `${((performance.now() - since) / 1000).toFixed(1)} s`;

async function onTheDrive() {
  assert.ok(!fs.existsSync(halo), `${halo} is there already`);
  const { page, said } = await open();
  await give(page, drive);

  let since = performance.now();
  assert.ok(await page.locator('#drive .no-drives').isHidden());
  await page.getByRole('button', { name: 'Open USB drive' }).click();
  assert.strictEqual(await finished(page), 'Halo 360 FPS is on the drive.');
  console.log(`made on the drive in ${seconds(since)}`);
  assertOnDrive();
  assert.ok(!fs.existsSync(path.join(drive, `._${FOLDER}`)));

  fs.mkdirSync(path.join(halo, 'saves'));
  fs.writeFileSync(path.join(halo, 'saves/player'), 'a save');
  const largest = names.map((name) => path.join(halo, 'maps', name)).sort((a, b) => fs.statSync(b).size - fs.statSync(a).size)[0];
  const spoiled = fs.openSync(largest, 'r+');
  fs.writeSync(spoiled, 'spoiled', Math.floor(fs.statSync(largest).size * 0.7));
  fs.closeSync(spoiled);
  fs.writeFileSync(path.join(halo, 'default.xex'), 'an older version');
  await again(page);
  await page.evaluate(() => maker.addEventListener('message', () => byId('stop').click(), { once: true }));
  await page.click('#to-drive');
  await page.locator('#stopped').waitFor();
  assert.strictEqual(fs.readFileSync(path.join(halo, 'default.xex'), 'utf8'), 'an older version');
  since = performance.now();
  await page.click('#to-drive');
  assert.strictEqual(await finished(page), `Halo 360 FPS is on the drive. 2 files were written, ${Object.keys(wanted).length - 2} there already.`);
  console.log(`after a stop, mended and brought up to date in ${seconds(since)}`);
  assertOnDrive();
  assert.strictEqual(fs.readFileSync(path.join(halo, 'saves/player'), 'utf8'), 'a save');
  assert.deepStrictEqual(said, []);
}

// (put in front of the worker's code: it begins no file while it is held)
const holdable = () => {
  const code = `let held = false;
    addEventListener('message', (event) => { if ('hold' in event.data) { held = event.data.hold; event.stopImmediatePropagation(); } });
    const write = FileSystemFileHandle.prototype.createWritable;
    FileSystemFileHandle.prototype.createWritable = async function (...more) { while (held) await new Promise((done) => setTimeout(done, 20)); return write.apply(this, more); };`;
  const Whole = Blob;
  window.Blob = class extends Whole {
    constructor(parts, options) {
      super(options?.type === 'text/javascript' ? [code, ...parts] : parts, options);
    }
  };
};

// what the page does when things go otherwise, on a folder of this computer
async function whenThingsGoOtherwise() {
  const folder = path.join(scratch, 'drive');
  fs.mkdirSync(folder);
  const { page, said } = await open(holdable);
  await give(page, folder);
  const hold = (held) => page.evaluate((held) => maker.postMessage({ hold: held }), held);
  const begin = async () => {
    await hold(true);
    await page.click('#to-drive');
    await page.waitForFunction(() => working);
  };
  const stop = async () => {
    await page.click('#stop');
    await hold(false);
    await page.locator('#stopped').waitFor();
  };

  await begin();
  assert.strictEqual(await focused(page), 'Writing to the USB drive');
  await page.evaluate(() => takeImage(new File(['another'], 'another.iso')));
  assert.deepStrictEqual(await screens(page), ['work'], 'a file that came during a copy was taken');
  await stop();
  assert.strictEqual(await focused(page), 'to-drive');

  const program = await page.evaluate(() => {
    const [first] = document.querySelectorAll('.program');
    const { textContent } = first;
    first.textContent = `${textContent.slice(0, 5000)}AAAA${textContent.slice(5004)}`;
    return textContent;
  });
  await page.click('#to-drive');
  await page.locator('#drive-problem').waitFor();
  assert.strictEqual(await page.locator('#drive-problem').textContent(), 'This installer is damaged. Download it again.');
  assert.deepStrictEqual(await screens(page), ['drive']);
  assert.strictEqual(await focused(page), 'to-drive');
  assert.ok(await page.locator('#stopped').isHidden());
  await page.evaluate((text) => { document.querySelector('.program').textContent = text; }, program);

  await begin();
  const asks = page.waitForEvent('dialog');
  page.close({ runBeforeUnload: true }).catch(() => {});
  const dialog = await asks;
  assert.strictEqual(dialog.type(), 'beforeunload');
  await dialog.dismiss();
  await stop();

  await page.locator('#to-drive').dblclick();
  await finished(page);
  assert.strictEqual(await focused(page), 'Start it in Aurora');
  await press(page, 'Next', 'disk');
  await press(page, 'Back', 'done');
  await again(page);
  assert.strictEqual(await focused(page), 'Open your USB drive');
  await page.click('#to-drive');
  assert.match(await finished(page), /was on the drive already/);

  // the first of two images is answered when the second has been picked already
  await page.evaluate(() => {
    const first = image;
    takeImage(first);
    takeImage(new File(['nothing'], 'nothing.iso'));
  });
  await page.locator('#disc-problem').waitFor();
  await page.waitForTimeout(500);
  assert.deepStrictEqual(await screens(page), ['disc'], 'an older answer was taken');
  assert.ok(await page.getByRole('button', { name: 'Next' }).isHidden(), 'there is a way on without a disc image');
  assert.deepStrictEqual(said, []);
  console.log('stops, tells that it is damaged, takes no other file meanwhile, asks before it is closed');
}

async function inAnotherBrowser() {
  const { page, said } = await open(() => delete Window.prototype.showDirectoryPicker && delete window.showDirectoryPicker);
  assert.ok(await page.locator('#drive .no-drives').isVisible() && await page.locator('#to-drive').isDisabled());
  await page.setInputFiles('#disc-file', { name: 'holiday.iso', mimeType: '', buffer: Buffer.alloc(200000) });
  await page.locator('#disc-problem').waitFor();
  assert.strictEqual(await page.locator('#disc-problem').textContent(), 'Wrong file. Please use original Xbox Halo disk.');
  // the two questions, backwards, and what a No leads to
  await press(page, 'Back', 'dashboard');
  await press(page, 'No', 'aurora');
  assert.match(await page.getByRole('link', { name: 'Download Aurora' }).getAttribute('href'), /^https:\/\/phoenix\.xboxunity\.net\/.*\.rar$/);
  await press(page, 'OK, Aurora is installed', 'dashboard');
  await press(page, 'Back', 'unlocked');
  await press(page, 'No', 'unlock');
  assert.match(await page.getByRole('link', { name: 'BadBuilder' }).getAttribute('href'), /BadBuilder$/);
  assert.strictEqual(await page.getByRole('link', { name: 'Show me how' }).getAttribute('href'), 'https://www.youtube.com/watch?v=xLSnMr483OQ');
  await press(page, 'Back', 'unlocked');
  assert.strictEqual(await focused(page), 'Is your Xbox unlocked (ABadAvatar, RGH or JTAG)?');
  await press(page, 'No', 'unlock');
  await press(page, 'OK, my Xbox is jailbroken', 'dashboard');
  await press(page, 'Back', 'unlocked');
  await press(page, 'Back', 'start');
  assert.ok(await page.locator('#start .no-drives').isVisible());
  await page.getByRole('button', { name: 'About and licences' }).click();
  assert.match(await page.getByRole('dialog').textContent(), /not endorsed by or affiliated with Microsoft/);
  assert.match(await page.getByRole('dialog').textContent(), /Version \d+\.\d+/);
  assert.match(await page.getByRole('link', { name: 'Source code' }).getAttribute('href'), /^https:\/\//);
  await page.getByRole('button', { name: 'The licences of all its parts' }).click();
  assert.match(await page.locator('#licences').textContent(), /GNU AFFERO GENERAL PUBLIC LICENSE/);
  assert.strictEqual(await page.locator('#licences').evaluate((dialog) => dialog.scrollTop), 0);
  await page.keyboard.press('Escape');
  await page.keyboard.press('Escape');
  assert.ok(await page.getByRole('dialog').isHidden());
  assert.deepStrictEqual(said, []);
  // the last screen's Close: this tab the browser does not let the page close, one that a page opened it does
  await page.evaluate(() => go('disk'));
  await press(page, 'Next', 'enjoy');
  for (const [name, address] of [['Subscribe', /^https:\/\/www\.youtube\.com\/@\w+/], ['Contribute', /^https:\/\/venmo\.com\/u\/\w+$/], ['any of my videos', /^https:\/\/www\.youtube\.com\/@\w+\/videos$/]]) {
    const link = page.getByRole('link', { name, exact: true });
    assert.match(await link.getAttribute('href'), address);
    assert.strictEqual(await link.getAttribute('target'), '_blank');
  }
  await press(page, 'Close', 'start');
  const [another] = await Promise.all([page.waitForEvent('popup'), page.evaluate(() => { window.open(location.href); })]);
  await another.waitForFunction(() => typeof go === 'function');
  await another.evaluate(() => go('enjoy'));
  await Promise.all([another.waitForEvent('close'), another.getByRole('button', { name: 'Close', exact: true }).click()]);
  console.log('a browser that cannot open a drive says so; a file that is no disc image is told; a No leads to help and back to its question');
}

try {
  await Promise.all([onTheDrive(), inAnotherBrowser(), whenThingsGoOtherwise()]);
  // (the pictures and the letters are in the file as data:, the worker's code is a blob:)
  assert.deepStrictEqual([...new Set(asked.filter((address) => !/^(data|blob):/.test(address)))], [pathToFileURL(installer).href], 'the page asked for something');
  console.log('installer: PASS');
} finally {
  await browser.close();
  fs.rmSync(scratch, { recursive: true, force: true });
}
