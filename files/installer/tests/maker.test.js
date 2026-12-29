// The site's worker (installer/maker.js) with a made-up disc and a drive
// in memory that can be told to fail.   node --test "installer/tests/*.test.js"

'use strict';

const test = require('node:test');
const assert = require('node:assert');
const crypto = require('node:crypto');
const zlib = require('node:zlib');
const maker = require('../maker.js');
const { discImage, executable, map, picture } = require('./disc.js');

const PIECE = 8 * 1024 * 1024;

// ---------- a drive in memory, as the browser hands one out

class DriveFile {
  constructor(name, drive, folder, bytes = Buffer.alloc(0)) {
    Object.assign(this, { name, drive, folder, bytes });
  }

  async getFile() {
    const file = new File([this.bytes], this.name);
    if (this.unreadable) file.slice = () => ({ arrayBuffer: async () => { throw new DOMException('', 'NotReadableError'); } });
    return file;
  }

  async createWritable() {
    const pieces = [];
    return {
      write: async (bytes) => {
        this.drive.beforeWrite(this.name);
        pieces.push(Buffer.from(bytes));
      },
      close: async () => {
        this.bytes = this.drive.whatIsKept(this.name, Buffer.concat(pieces));
        if (this.drive.ofAMac) this.folder.add(`._${this.name}`);
      },
      abort: async () => this.drive.aborted.push(this.name),
    };
  }

  // (to a name, or to a folder and a name)
  async move(...to) {
    const name = to.pop();
    if (!to.length && this.drive.topOfWindows) throw new DOMException('', 'NotAllowedError');
    assert.ok(!to.length || to[0] === this.folder, `${name} goes to another folder`);
    const { held } = this.folder;
    held.delete(this.name);
    if (held.delete(`._${this.name}`)) this.folder.add(`._${name}`);
    this.name = name;
    held.set(name, this);
    this.drive.named.push(name);
  }
}

class DriveFolder {
  constructor(name, drive) {
    Object.assign(this, { name, drive, held: new Map() });
  }

  add(name, bytes) {
    this.held.set(name, new DriveFile(name, this.drive, this, bytes));
    return this.held.get(name);
  }

  entry(name, create, kind) {
    if (!this.held.has(name)) {
      if (!create) throw new DOMException(name, 'NotFoundError');
      this.held.set(name, new kind(name, this.drive, this));
      if (this.drive.ofAMac && kind === DriveFolder) this.add(`._${name}`);
    }
    return this.held.get(name);
  }

  async removeEntry(name) {
    if (!this.held.delete(name)) throw new DOMException(name, 'NotFoundError');
  }

  async getDirectoryHandle(name, { create = false } = {}) {
    return this.entry(name, create, DriveFolder);
  }

  async getFileHandle(name, { create = false } = {}) {
    return this.entry(name, create, DriveFile);
  }

  // every file below, by its path
  all(before = '') {
    return Object.assign({}, ...[...this.held].map(([name, entry]) => (entry instanceof DriveFolder ?
      entry.all(`${before}${name}/`) : { [before + name]: entry.bytes })));
  }
}

function newDrive(name = 'STICK') {
  const drive = { named: [], aborted: [], beforeWrite: () => {}, whatIsKept: (file, bytes) => bytes };
  drive.root = new DriveFolder(name, drive);
  return drive;
}

const halosFolder = (drive) => drive.root.getDirectoryHandle('Halo 360 FPS');
const mapsFolder = async (drive) => (await halosFolder(drive)).getDirectoryHandle('maps');

// ---------- the disc and our program

const tga = picture();
const maps = { 'ui.map': map(5000), 'a10.map': map(2 * PIECE + 5), 'bloodgulch.map': map(PIECE) };
const blobs = Object.entries(maps).map(([name, blob]) => ({ name, blob }));
const image = discImage(blobs, executable(tga));

function program(version, files = { 'halo_shaders.bin': Buffer.from('shaders ' + version), nxeart: Buffer.from('LIVE ' + version), 'default.xex': Buffer.from('XEX2 ' + version) }) {
  return Object.entries(files).map(([name, bytes]) => ({ name, size: bytes.length, packed: zlib.gzipSync(bytes).toString('base64'), sha256: crypto.createHash('sha256').update(bytes).digest('hex') }));
}

const wanted = (version, folder = 'Halo 360 FPS/') => ({
  ...Object.fromEntries(Object.entries(maps).map(([name, bytes]) => [`${folder}maps/${name}`, bytes])),
  [`${folder}maps/loading.tga`]: tga,
  [`${folder}halo_shaders.bin`]: Buffer.from('shaders ' + version),
  [`${folder}nxeart`]: Buffer.from('LIVE ' + version),
  [`${folder}default.xex`]: Buffer.from('XEX2 ' + version),
});

function assertHolds(drive, expected) {
  const found = drive.root.all();
  assert.deepStrictEqual(Object.keys(found).sort(), Object.keys(expected).sort());
  for (const [name, bytes] of Object.entries(expected)) assert.ok(bytes.equals(found[name]), `${name} is another`);
}

const silent = () => {};
const make = async (version, drive, report = silent) => maker.toDrive(await maker.everything(image, program(version)), drive.root, report);

// a stop, as the page asks for one: the next word of progress ends the job
const stopAt = (when) => ({ doing, file }) => {
  if (`${doing} ${file}` === when) throw new Error('stopped');
};

// ---------- the tests

test('the folder that Aurora starts is made, the program last', async () => {
  const drive = newDrive();
  const seen = [];
  assert.deepStrictEqual(await make('1.0', drive, (progress) => seen.push(progress)), { written: 7, kept: 0 });
  assertHolds(drive, wanted('1.0'));
  assert.deepStrictEqual(drive.named.slice(-3), ['halo_shaders.bin', 'nxeart', 'default.xex']);
  assert.ok(seen.every(({ done }, i) => i === 0 || done >= seen[i - 1].done), 'the progress goes back');
  assert.strictEqual(seen.at(-1).done, seen.at(-1).total);
});

test('a second run writes only what is new or damaged, and leaves the saves alone', async () => {
  const drive = newDrive();
  await make('1.0', drive);
  (await (await halosFolder(drive)).getDirectoryHandle('saves', { create: true })).add('player', Buffer.from('my save'));
  drive.named.length = 0;
  assert.deepStrictEqual(await make('1.0', drive), { written: 0, kept: 7 });
  assert.deepStrictEqual(drive.named, []);

  const a10 = await (await mapsFolder(drive)).getFileHandle('a10.map');
  a10.bytes = Buffer.from(a10.bytes);
  a10.bytes[2 * PIECE + 1] ^= 1;
  (await (await mapsFolder(drive)).getFileHandle('bloodgulch.map')).unreadable = true;
  assert.deepStrictEqual(await make('1.1', drive), { written: 5, kept: 2 });
  assert.deepStrictEqual(drive.named, ['a10.map', 'bloodgulch.map', 'halo_shaders.bin', 'nxeart', 'default.xex']);
  assertHolds(drive, { ...wanted('1.1'), 'Halo 360 FPS/saves/player': Buffer.from('my save') });
});

test('the folder itself may be chosen in the place of its drive', async () => {
  const drive = newDrive('Halo 360 FPS');
  await make('1.0', drive);
  assertHolds(drive, wanted('1.0', ''));
});

// Before a rename Chrome looks for the permission to write under the new name, in
// the folders above it, and leaves out the top of a drive (E:\ on Windows), which
// is what a player chooses. With the folder given too it goes by that folder's own
// permission. (Chromium 159: GetRenamePermission and AncestorHasActivePermission)
test('a drive of Windows, chosen at its top, takes the files', async () => {
  const drive = newDrive('\\');
  drive.topOfWindows = true;
  assert.deepStrictEqual(await make('1.0', drive), { written: 7, kept: 0 });
  assertHolds(drive, wanted('1.0'));
});

test('what macOS and a closed browser leave beside our files goes again, and only that', async () => {
  const drive = newDrive();
  drive.root.add('._Holiday');
  drive.ofAMac = true;
  const halo = await drive.root.getDirectoryHandle('Halo 360 FPS', { create: true });
  halo.add('default.xex.part', Buffer.from('half'));
  halo.add('default.xex.part.crswap', Buffer.from('half'));
  await make('1.0', drive);
  assertHolds(drive, { ...wanted('1.0'), '._Holiday': Buffer.alloc(0) });
});

test('a drive that fails leaves what is whole and nothing else, and the next run goes on from there', async () => {
  const drive = newDrive();
  drive.beforeWrite = (name) => {
    if (name === 'bloodgulch.map.part') throw new DOMException('', 'QuotaExceededError');
  };
  await assert.rejects(make('1.0', drive), { name: 'QuotaExceededError' });
  assert.deepStrictEqual(drive.aborted, ['bloodgulch.map.part']);
  const left = Object.keys(drive.root.all());
  assert.ok(left.length && left.every((name) => /^Halo 360 FPS\/maps\/(ui\.map|a10\.map|loading\.tga)$/.test(name)), left.join());
  drive.beforeWrite = silent;
  assert.deepStrictEqual(await make('1.0', drive), { written: 7 - left.length, kept: left.length });
  assertHolds(drive, wanted('1.0'));
});

test('a stop, at any moment of an update, leaves the older version whole', async () => {
  for (const when of ['Checking ui.map', 'Writing halo_shaders.bin', 'Checking halo_shaders.bin', 'Writing nxeart', 'Checking nxeart', 'Writing default.xex', 'Checking default.xex']) {
    const drive = newDrive();
    await make('1.0', drive);
    await assert.rejects(make('1.1', drive, stopAt(when)), /stopped/);
    assertHolds(drive, wanted('1.0'));
  }
});

test('a file that the drive keeps wrongly is told', async () => {
  for (const spoil of [(bytes) => Buffer.concat([bytes.subarray(0, -1), Buffer.from([bytes.at(-1) ^ 0x80])]), (bytes) => bytes.subarray(1)]) {
    const drive = newDrive();
    drive.whatIsKept = (name, bytes) => (name === 'a10.map.part' ? spoil(bytes) : bytes);
    await assert.rejects(make('1.0', drive), /a10\.map does not read back/);
    assert.ok(!Object.keys(drive.root.all()).some((name) => /a10|default|part/.test(name)));
  }
});

test('an installer that is damaged says so', async () => {
  const [shaders, , xex] = program('1.0');
  const [, , another] = program('1.1');
  assert.strictEqual((await maker.ourFiles([shaders, xex])).length, 2);
  for (const packed of [another.packed, xex.packed.slice(0, 20), xex.packed.replace(/^..../, '!!!!'), '']) {
    await assert.rejects(maker.ourFiles([shaders, { ...xex, packed }]), { message: 'This installer is damaged. Download it again.' });
  }
});

test('another game\'s disc, one that is cut short and one that is gone are told', async () => {
  const other = discImage([{ name: 'ui.map', blob: map(5000, { version: 8 }) }], executable(tga));
  await assert.rejects(maker.everything(other, program('1.0')), { message: 'Wrong file. Please use original Xbox Halo disk.' });
  await assert.rejects(maker.everything(new File([Buffer.alloc(200000)], 'holiday.iso'), program('1.0')), { message: 'Wrong file. Please use original Xbox Halo disk.' });
  await assert.rejects(maker.everything(image.slice(0, image.size - 4 * PIECE), program('1.0')), { message: 'Incomplete xiso' });
  const gone = { size: image.size, slice: () => ({ arrayBuffer: async () => { throw new DOMException('', 'NotReadableError'); } }) };
  await assert.rejects(maker.everything(gone, program('1.0')), { message: 'The xiso can\'t be read' });
});

test('a whole disc\'s image, and a European one with a folder for each language', async () => {
  for (const options of [{ partition: 0x18300000 }, { folder: 'maps_en' }]) {
    const files = await maker.everything(discImage(blobs, executable(tga), options), program('1.0'));
    assert.strictEqual(files.length, 7);
  }
});
