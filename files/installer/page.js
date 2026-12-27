/*
PAGE.JS

The page: a series of screens, one at a time. The start, the disc image, the
drive, the writing, and then what to do on the Xbox. The work is done by a
worker, maker.js, whose messages are described there. The drive is written to
by the File System Access API, which only some browsers have (Chrome and
Edge); in the others the page says so.

make.py puts all of it into one file, which is opened from the disk like a
document. A browser lets such a page load nothing, so the worker's code and
our program lie in the page as text.
*/

'use strict';

const byId = (id) => document.getElementById(id);
// (a file gets its name on the drive by a rename)
const writesToDrives = 'showDirectoryPicker' in window && 'move' in FileSystemFileHandle.prototype;
const DAMAGED = 'This installer is damaged. Download it again.';

let maker = null;
let image = null;
let job = 0;
let working = false;
let choosing = false;
let began = 0;

// ---------- the screens

function go(name) {
  for (const screen of document.querySelectorAll('.screen')) screen.hidden = screen.id !== name;
  window.scrollTo(0, 0);
  byId(name).querySelector('h1, h2').focus();
}

function show(id, shown = true) {
  byId(id).hidden = !shown;
}

function discProblem(message) {
  byId('disc-problem').textContent = message;
  show('disc-problem', Boolean(message));
}

function driveProblem(message) {
  byId('drive-problem').textContent = message;
  show('failed', Boolean(message));
}

const gigabytes = (bytes) => `${(bytes / 1e9).toFixed(1)}GB`;

// ---------- the worker's jobs

function startMaker() {
  const code = new Blob([byId('maker').textContent], { type: 'text/javascript' });
  maker = new Worker(URL.createObjectURL(code));
  maker.onmessage = ({ data }) => {
    if (data.job === job) answers[data.type](data);
  };
  maker.onerror = () => answers.problem({ message: DAMAGED });
}

function ask(type, more = {}) {
  if (!maker) startMaker();
  job++;
  maker.postMessage({ type, job, image, ...more });
}

// Our files, { name, size, sha256, packed } each.
function program() {
  return [...document.querySelectorAll('.program')].map(({ dataset, textContent }) => ({ ...dataset, size: Number(dataset.size), packed: textContent }));
}

const answers = {
  found({ files, bytes }) {
    byId('disc-found').textContent = `This is it: ${files} maps, ${gigabytes(bytes)}.`;
    show('disc-looking', false);
    show('disc-good');
    go('drive');
  },

  progress({ doing, file, done, total }) {
    ring(done / total);
    byId('work-file').textContent = `${doing} ${file}`;
    byId('work-left').textContent = timeLeft(done / total);
  },

  made({ written, kept }) {
    endWork('done');
    byId('made-words').textContent = written ?
      `Halo 360 FPS is on the drive${kept ? `. ${written} ${written === 1 ? 'file was' : 'files were'} written, ${kept} there already` : ''}.` :
      'Halo 360 FPS was on the drive already, whole and up to date.';
  },

  stopped() {
    endWork('drive');
    show('stopped');
    byId('to-drive').focus();
  },

  problem({ message }) {
    if (working) {
      endWork('drive');
      driveProblem(message);
      byId('to-drive').focus();
      return;
    }
    image = null;
    show('disc-looking', false);
    discProblem(message);
  },
};

// ---------- the disc image

function takeImage(file) {
  if (working || choosing || !file) return;
  image = file;
  discProblem('');
  driveProblem('');
  show('stopped', false);
  show('disc-good', false);
  byId('disc-name').textContent = file.name;
  show('disc-looking');
  go('disc');
  ask('look');
}

// ---------- the drive

function startWork(drive) {
  working = true;
  began = performance.now();
  driveProblem('');
  show('stopped', false);
  byId('work-file').textContent = 'Unpacking Halo 360 FPS';
  byId('work-left').textContent = '';
  ring(0);
  go('work');
  ask('drive', { drive, program: program() });
}

function endWork(next) {
  working = false;
  go(next);
}

async function openDrive() {
  if (choosing) return;
  choosing = true;
  try {
    startWork(await window.showDirectoryPicker({ id: 'halo-360-fps', mode: 'readwrite' }));
  } catch (error) {
    if (error.name !== 'AbortError') driveProblem('The browser does not open that place. Choose the USB drive itself.');
  } finally {
    choosing = false;
  }
}

// How far the ring of four quarters is lit, from the top right one round.
function ring(part) {
  document.querySelectorAll('#ring .lit').forEach((quarter, i) => {
    const lit = Math.min(1, Math.max(0, part * 4 - i));
    quarter.style.strokeDasharray = `${lit} 1`;
    quarter.style.visibility = lit ? 'visible' : 'hidden';
  });
  const percent = Math.floor(part * 100);
  byId('percent').textContent = `${percent}%`;
  byId('ring').setAttribute('aria-valuenow', String(percent));
}

function timeLeft(part) {
  const seconds = (performance.now() - began) / 1000;
  if (seconds < 5 || part < 0.02) return '';
  const minutes = Math.round(seconds * (1 - part) / part / 60);
  return minutes < 1 ? 'less than a minute left' : `about ${minutes} minute${minutes === 1 ? '' : 's'} left`;
}

// ---------- the start

for (const button of document.querySelectorAll('[data-go]')) button.addEventListener('click', () => go(button.dataset.go));
byId('disc-file').addEventListener('change', ({ target }) => {
  takeImage(target.files[0]);
  target.value = '';
});
byId('to-drive').addEventListener('click', openDrive);
byId('stop').addEventListener('click', () => maker.postMessage({ type: 'stop' }));
for (const name of ['about', 'licences']) byId(`open-${name}`).addEventListener('click', () => byId(name).showModal());
// (a browser lets a page close only some tabs; in the others it stands at its beginning again)
byId('close').addEventListener('click', () => {
  window.close();
  go('start');
});

// (a disc image may also be dropped on the page, whatever screen is on)
document.addEventListener('dragover', (event) => event.preventDefault());
document.addEventListener('drop', (event) => {
  event.preventDefault();
  if (!event.dataTransfer.items[0]?.webkitGetAsEntry?.()?.isDirectory) {
    takeImage(event.dataTransfer.files[0]);
  } else if (!working) {
    go('disc');
    discProblem('That\'s a folder, not an xiso');
  }
});

window.addEventListener('beforeunload', (event) => {
  if (working) event.preventDefault();
});

for (const note of document.querySelectorAll('.no-drives')) note.hidden = writesToDrives;
byId('to-drive').disabled = !writesToDrives;
