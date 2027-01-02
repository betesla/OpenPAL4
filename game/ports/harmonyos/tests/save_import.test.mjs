// Run the production ArkTS service against an isolated local filesystem (Node >= 22.13).
// Replace the picker and file APIs; exercise the real planning and commit path.
import assert from 'node:assert/strict';
import * as io from 'node:fs';
import { stripTypeScriptTypes } from 'node:module';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';

const source = io.readFileSync(new URL(
  '../ohos-app/entry/src/main/ets/services/SaveManagerService.ets', import.meta.url), 'utf8');
const service = stripTypeScriptTypes(source.replace(/^import .* from '@kit\.[^']+';$/gm, '')
  .replace(/^export /gm, ''));
const loadService = new Function('fs', 'picker', 'hilog', service + '\nreturn SaveManagerService;');

function setup(t, { existing = 1, incoming = [0], fail = () => false, shortWrite = false } = {}) {
  const root = io.mkdtempSync(join(tmpdir(), 'pal4-save-test-')).replaceAll('\\', '/');
  t.after(() => io.rmSync(root, { recursive: true, force: true }));
  const dir = root + '/saves/save';
  const input = root + '/input';
  io.mkdirSync(dir, { recursive: true });
  io.mkdirSync(input);
  const uris = [];
  for (const ext of ['dat', 'png']) {
    for (let i = 0; i < existing; i++) io.writeFileSync(dir + '/' + i + '.' + ext, 'old' + i);
    for (const i of incoming) {
      const uri = input + '/' + i + '.' + ext;
      io.writeFileSync(uri, 'new' + i);
      uris.push(uri);
    }
  }
  function check(op, path) {
    if (fail(op, path)) throw new Error('injected ' + op + ': ' + path);
  }
  const fs = {
    OpenMode: { READ_ONLY: 0, WRITE_ONLY: 1, TRUNC: 2, CREATE: 4 },
    accessSync: io.existsSync, statSync: io.statSync, listFileSync: io.readdirSync,
    mkdirSync: (path, recursive = false) => io.mkdirSync(path, { recursive }),
    rmdirSync: io.rmdirSync, unlinkSync: io.unlinkSync, closeSync: io.closeSync,
    openSync(path, mode) {
      if (mode) check('stage', path);
      return { fd: io.openSync(path, mode ? 'w' : 'r') };
    },
    readSync(fd, data, { offset, length }) {
      return io.readSync(fd, new Uint8Array(data), 0, length, offset);
    },
    writeSync(fd, data, { offset, length }) {
      return io.writeSync(fd, new Uint8Array(data), 0, shortWrite ? Math.min(65535, length) : length, offset);
    },
    copyFileSync(src, dest) {
      check('backup', src);
      io.copyFileSync(src, dest);
    },
    renameSync(src, dest) {
      check(src.includes('/stage/') ? 'publish' : 'restore', dest);
      io.renameSync(src, dest);
    }
  };
  const picker = {
    DocumentSelectOptions: class {}, DocumentSelectMode: { FILE: 1 },
    DocumentViewPicker: class { async select() { return uris; } }
  };
  const Service = loadService(fs, picker, { info() {}, error() {} });
  const instance = new Service(root);
  return {
    root, input, dir,
    run: (policy = 'overwrite') => instance.importSaves({ filesDir: root }, policy, () => {}),
    pair: i => ['dat', 'png'].map(ext => io.readFileSync(dir + '/' + i + '.' + ext, 'utf8')),
    leftovers: () => io.readdirSync(root).filter(name => name.startsWith('.pal4_import_'))
  };
}

for (const [op, file] of [['stage', '0.png'], ['backup', '0.png'], ['publish', '0.dat'], ['publish', '0.png']]) {
  test(op + ' failure on ' + file + ' preserves both originals', async t => {
    const f = setup(t, { fail: (action, path) => action === op && path.endsWith('/' + file) });
    const result = await f.run();
    assert.equal(result.done, 0);
    assert.deepEqual(f.pair(0), ['old0', 'old0']);
    assert.deepEqual(f.leftovers(), []);
  });
}

test('failed rollback keeps the only backup, reports it and stops importing', async t => {
  const f = setup(t, { existing: 2, incoming: [0, 1],
    fail: (op, path) => op === 'restore' || (op === 'publish' && path.endsWith('/0.png')) });
  const result = await f.run();
  assert.equal(result.done, 0);
  const [backup] = f.leftovers();
  assert.match(backup, /_backup$/);
  assert.ok(result.warnings[0].includes(backup));
  assert.equal(io.readFileSync(f.root + '/' + backup + '/0.dat', 'utf8'), 'old0');
  assert.deepEqual(f.pair(1), ['old1', 'old1']);
});

test('failed second publish on a new slot removes the first file', async t => {
  const f = setup(t, { existing: 0, fail: (op, path) => op === 'publish' && path.endsWith('.png') });
  assert.equal((await f.run()).done, 0);
  assert.deepEqual(io.readdirSync(f.dir), []);
});

test('overwrite preserves bytes across chunk boundaries and short writes', async t => {
  const f = setup(t, { shortWrite: true });
  const data = Buffer.alloc(1024 * 1024 + 47, 3);
  data.fill(55, 60000, 200000);
  data.fill(99, 1024 * 1024);
  io.writeFileSync(f.input + '/0.dat', data);
  assert.equal((await f.run()).done, 1);
  assert.deepEqual(io.readFileSync(f.dir + '/0.dat'), data);
  assert.equal(io.readFileSync(f.dir + '/0.png', 'utf8'), 'new0');
  assert.deepEqual(f.leftovers(), []);
});

test('rename reserves both direct and already planned slots', async t => {
  const f = setup(t, { existing: 2, incoming: [0, 1, 2] });
  const result = await f.run('rename');
  assert.equal(result.done, 3);
  assert.equal(result.renamed, 2);
  for (const [i, value] of ['old0', 'old1', 'new2', 'new0', 'new1'].entries()) {
    assert.deepEqual(f.pair(i), [value, value]);
  }
});

test('one free slot commits exactly one incoming pair', async t => {
  const f = setup(t, { existing: 99, incoming: [0, 1] });
  const result = await f.run('rename');
  assert.equal(result.done, 1);
  assert.equal(result.skipped, 1);
  assert.deepEqual(f.pair(99), ['new0', 'new0']);
});
