/*
DISC.JS

A disc image like that of Halo: Combat Evolved for the site's tests: a maps
folder and a default.xbe that holds the loading screen's picture, in the
layout that installer/xiso-worker.js describes. The image is a Blob made
of the given ones, so real maps are not read until somebody reads them.
*/

'use strict';

const SECTOR = 2048;
const DESCRIPTOR_SECTOR = 32;
const MAGIC = Buffer.from('MICROSOFT*XBOX*MEDIA', 'latin1');
const WIDTH = 320;
const HEIGHT = 240;

// A directory's table: every entry has only a right one, so the tree is a
// list (at most 64 deep, which is all the reader follows).
function table(entries) {
  const sorted = [...entries].sort((a, b) => (a.name.toLowerCase() < b.name.toLowerCase() ? -1 : 1));
  const lengths = sorted.map(({ name }) => (14 + name.length + 3) & ~3);
  const bytes = Buffer.alloc(Math.ceil(lengths.reduce((a, b) => a + b, 0) / SECTOR) * SECTOR, 0xFF);
  let at = 0;
  sorted.forEach(({ name, sector, size, directory }, i) => {
    bytes.writeUInt16LE(0, at);
    bytes.writeUInt16LE(i + 1 < sorted.length ? (at + lengths[i]) / 4 : 0, at + 2);
    bytes.writeUInt32LE(sector, at + 4);
    bytes.writeUInt32LE(size, at + 8);
    bytes[at + 12] = directory ? 0x10 : 0x20;
    bytes[at + 13] = name.length;
    bytes.write(name, at + 14, 'latin1');
    at += lengths[i];
  });
  return bytes;
}

// The image of maps ({ name, blob }) and an executable, its game partition
// beginning at partition.
function discImage(maps, xbe, { partition = 0, folder = 'maps' } = {}) {
  const parts = [Buffer.alloc(partition)];
  let sector = 0;
  const add = (blob) => {
    const size = blob.size ?? blob.length;
    const at = sector;
    const sectors = Math.ceil(size / SECTOR);
    parts.push(blob, Buffer.alloc(sectors * SECTOR - size));
    sector += sectors;
    return { sector: at, size };
  };
  const ahead = Buffer.alloc(DESCRIPTOR_SECTOR * SECTOR);
  add(ahead);
  const descriptor = Buffer.alloc(SECTOR);
  add(descriptor);
  // (the tables come first, as the usual tools put them, and are filled in when it is known where the files lie)
  const rootEntries = [{ name: folder, directory: true, sector: 0, size: 0 }, { name: 'default.xbe', sector: 0, size: 0 }];
  const root = add(table(rootEntries));
  const mapsTable = add(table(maps.map(({ name }) => ({ name, sector: 0, size: 0 }))));
  const [rootAt, mapsAt] = [parts.length - 4, parts.length - 2];
  parts[mapsAt] = table(maps.map(({ name, blob }) => ({ name, ...add(blob) })));
  Object.assign(rootEntries[0], mapsTable);
  Object.assign(rootEntries[1], add(xbe));
  parts[rootAt] = table(rootEntries);
  MAGIC.copy(descriptor, 0);
  MAGIC.copy(descriptor, 0x7EC);
  descriptor.writeUInt32LE(root.sector, 0x14);
  descriptor.writeUInt32LE(root.size, 0x18);
  return new File(parts, 'halo.iso');
}

// An executable that holds this picture (a loading.tga: 24 bits, rows from
// the bottom, greys of four bits) as the game's does.
function executable(tga) {
  const runs = [];
  let grey = -1;
  let run = 0;
  for (let y = HEIGHT - 1; y >= 0; y--) {
    for (let x = 0; x < WIDTH; x++) {
      const value = tga[18 + (y * WIDTH + x) * 3] >> 4;
      if (value === grey && run < 15) {
        run++;
        continue;
      }
      if (run) runs.push((run << 4) | grey);
      grey = value;
      run = 1;
    }
  }
  runs.push((run << 4) | grey);
  const size = Buffer.alloc(8);
  size.writeUInt32LE(WIDTH, 0);
  size.writeUInt32LE(HEIGHT, 4);
  return Buffer.concat([Buffer.from('XBEH'), Buffer.alloc(1021, 7), size, Buffer.from(runs), Buffer.alloc(99, 1)]);
}

// A made-up picture of that kind.
function picture() {
  const tga = Buffer.alloc(18 + WIDTH * HEIGHT * 3);
  tga[2] = 2;
  tga.writeUInt16LE(WIDTH, 12);
  tga.writeUInt16LE(HEIGHT, 14);
  tga[16] = 24;
  for (let i = 0; i < WIDTH * HEIGHT; i++) tga.fill(((i * 7) >> 6 & 15) << 4, 18 + i * 3, 21 + i * 3);
  return tga;
}

// A made-up map: a header the reader takes, then bytes that say where they
// are.
function map(size, { version = 5, build = '01.10.12.2276' } = {}) {
  const bytes = Buffer.alloc(size);
  for (let i = 0; i + 4 <= size; i += 4) bytes.writeUInt32LE((i * 2654435761 + size) >>> 0, i);
  bytes.fill(0, 0, 0x800);
  bytes.write('daeh', 0, 'latin1');
  bytes.writeUInt32LE(version, 4);
  bytes.write(build, 0x40, 'latin1');
  bytes.write('toof', 0x7FC, 'latin1');
  return bytes;
}

module.exports = { discImage, executable, map, picture };
