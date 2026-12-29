/*
MAKER.JS

The page's worker. Out of the player's disc image of Halo: Combat Evolved and
our program it makes the folder that Aurora starts, on the player's drive:

    Halo 360 FPS/  default.xex        our program
                   halo_shaders.bin   its shaders
                   nxeart             its pictures in Aurora
                   maps/              the disc's maps, byte for byte, and
                                      loading.tga, the loading screen's
                                      picture out of the disc's default.xbe

OpenCE's reader (installer/xiso-worker.js) reads the image and checks
each map as the game does; make.py puts it in front of this file. Our three
files come with the page's message, packed (gzip, as base64) and with their
sums.

- A file that is there already and holds the same is left alone. So a second
  run brings an older folder up to date, mends a damaged one, or goes on where
  the last one stopped.
- Any other is written beside its place ("a10.map.part"), read back, compared,
  and only then given its name. So a run that is broken off never leaves half
  a file under a name that the game reads.
- Our three files, which belong together, get their names last and at once.
  Aurora lists a folder by its default.xex: a new folder that is not complete
  is not among the games, and an older version stays whole until the new one
  is.
- macOS puts a file of its own beside each one that a browser writes to a
  FAT32 drive ("._a10.map", where the file came from); those go again.
- Nothing else is touched. The game keeps its saves in the same folder
  (saves/).

Messages from the page, each with the job's number: { type: 'look', image },
{ type: 'drive', image, drive, program } (a FileSystemDirectoryHandle, and
{ name, size, sha256, packed } for each of our files), and { type: 'stop' },
which ends the job that runs. Back come { type: 'progress',
doing, file, done, total } and one of { type: 'found', files, bytes },
{ type: 'made', written, kept }, { type: 'stopped' }, { type: 'problem',
message }.
*/

'use strict';

const inWorker = typeof importScripts === 'function';
const disc = inWorker ? { imageFiles } : require('./xiso-worker.js');

const FOLDER = 'Halo 360 FPS';
const MAPS = 'maps';
const PIECE = 8 * 1024 * 1024;

// ---------- what goes into the folder

// (OpenCE's reader says at length what is wrong with an image. For the player
// it is the wrong one, unless it is cut short or cannot be read at all)
async function mapsOf(image) {
  try {
    return (await disc.imageFiles(image)).map((file) => ({ ...file, map: true }));
  } catch (error) {
    if (error instanceof DOMException) throw new Error('The xiso can\'t be read');
    throw new Error(/ends before/.test(error.message) ? 'Incomplete xiso' : 'Wrong file. Please use original Xbox Halo disk.');
  }
}

async function unpacked(text) {
  const letters = atob(text);
  const bytes = new Uint8Array(letters.length);
  for (let i = 0; i < letters.length; i++) bytes[i] = letters.charCodeAt(i);
  const whole = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
  return new Uint8Array(await new Response(whole).arrayBuffer());
}

// Our files, { name, size, read } each, the program last.
async function ourFiles(program) {
  const files = [];
  for (const { name, size, sha256, packed } of program) {
    const bytes = await unpacked(packed).catch(() => new Uint8Array());
    const sum = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
    if (bytes.length !== size || Array.from(sum, (byte) => byte.toString(16).padStart(2, '0')).join('') !== sha256) {
      throw new Error('This installer is damaged. Download it again.');
    }
    files.push({ name, size, read: async (at, count) => bytes.subarray(at, at + count) });
  }
  return files;
}

async function everything(image, program) {
  return [...await mapsOf(image), ...await ourFiles(program)];
}

// The piece of a file that begins at at, whole or not at all.
async function piece(file, at) {
  const count = Math.min(PIECE, file.size - at);
  const bytes = await file.read(at, count).catch(() => []);
  if (bytes.length !== count) throw new Error(`${file.name} could not be read from the disc image. Is it still where it was?`);
  return bytes;
}

// ---------- on the drive

function same(a, b) {
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
  return true;
}

// Whether the file on the drive holds what this one does; one that cannot be
// read does not. step is told how far it is.
async function holds(handle, file, step) {
  const there = await handle.getFile().catch(() => null);
  if (there?.size !== file.size) return false;
  for (let at = 0; at < file.size; at += PIECE) {
    const wanted = await piece(file, at);
    const found = await there.slice(at, at + wanted.length).arrayBuffer().catch(() => null);
    if (!found || !same(wanted, new Uint8Array(found))) return false;
    step('Checking', at + wanted.length);
  }
  return true;
}

function remove(folder, name) {
  return folder.removeEntry(name).catch(() => {});
}

// The file, written beside its place and read back; null if the drive has it.
async function prepared(folder, file, step) {
  const older = await folder.getFileHandle(file.name).catch(() => null);
  if (older && await holds(older, file, step)) return null;
  const name = `${file.name}.part`;
  // (the browser's own, left by one that was closed in the middle)
  await remove(folder, `${name}.crswap`);
  const part = await folder.getFileHandle(name, { create: true });
  try {
    const out = await part.createWritable();
    try {
      for (let at = 0; at < file.size; at += PIECE) {
        const bytes = await piece(file, at);
        await out.write(bytes);
        step('Writing', at + bytes.length);
      }
      await out.close();
    } catch (error) {
      await out.abort().catch(() => {});
      throw error;
    }
    if (!await holds(part, file, (doing, done) => step(doing, file.size + done))) {
      throw new Error(`${file.name} does not read back from the drive as it was written. Try again, or use another drive.`);
    }
  } catch (error) {
    await remove(folder, name);
    throw error;
  }
  return part;
}

async function put(folder, part, name) {
  await part.move(folder, name);
  await remove(folder, `._${name}`);
}

// (a player who runs the page again may choose Halo's own folder)
async function halosFolder(drive) {
  if (drive.name === FOLDER) return drive;
  const folder = await drive.getDirectoryHandle(FOLDER, { create: true });
  await remove(drive, `._${FOLDER}`);
  return folder;
}

async function toDrive(files, drive, report) {
  const folder = await halosFolder(drive);
  const maps = await folder.getDirectoryHandle(MAPS, { create: true });
  await remove(folder, `._${MAPS}`);
  // (each file counts twice: written, and read back)
  const total = 2 * files.reduce((sum, file) => sum + file.size, 0);
  const ours = [];
  let behind = 0;
  let written = 0;
  try {
    for (const file of files) {
      const step = (doing, done) => report({ doing, file: file.name, done: behind + done, total });
      const part = await prepared(file.map ? maps : folder, file, step);
      if (part) written++;
      if (part && file.map) await put(maps, part, file.name);
      else if (part) ours.push([part, file.name]);
      behind += 2 * file.size;
      step('Checking', 0);
    }
  } catch (error) {
    for (const [, name] of ours) await remove(folder, `${name}.part`);
    throw error;
  }
  for (const [part, name] of ours) await put(folder, part, name);
  return { written, kept: files.length - written };
}

// ---------- the page's jobs

// What to tell the player about an error. The browser's own, all from the
// drive by now, are DOMExceptions, whose words are for programmers.
function said(error) {
  if (!(error instanceof DOMException)) return error.message || String(error);
  const reasons = {
    QuotaExceededError: 'The drive is full. Halo needs 6GB of free space.',
    NotAllowedError: 'The browser may not write there. Open the drive again and allow it to make changes.',
    NoModificationAllowedError: 'The drive cannot be written to. Is it write-protected, or in use by another program?',
    NotFoundError: 'The drive is gone. Was it unplugged?',
  };
  return `${reasons[error.name] || 'The drive did not take the files. Is it full, write-protected or unplugged?'} (${error.name})`;
}

if (inWorker) {
  let stop = new AbortController();
  onmessage = async ({ data: { type, job, image, drive, program } }) => {
    if (type === 'stop') {
      stop.abort();
      return;
    }
    stop = new AbortController();
    const { signal } = stop;
    const report = (progress) => {
      signal.throwIfAborted();
      postMessage({ type: 'progress', job, ...progress });
    };
    try {
      if (type === 'look') {
        const maps = await mapsOf(image);
        postMessage({ type: 'found', job, files: maps.filter((file) => /\.map$/i.test(file.name)).length,
          bytes: maps.reduce((sum, file) => sum + file.size, 0) });
        return;
      }
      const files = await everything(image, program);
      postMessage({ type: 'made', job, ...await toDrive(files, drive, report) });
    } catch (error) {
      postMessage(signal.aborted ? { type: 'stopped', job } : { type: 'problem', job, message: said(error) });
    }
  };
}

if (typeof module !== 'undefined') module.exports = { everything, ourFiles, toDrive };
