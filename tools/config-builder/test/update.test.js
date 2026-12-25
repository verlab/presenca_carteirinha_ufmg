import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { validate, validateUpdate, LIMITS } from '../src/validate.js';
import { buildUpdateFiles } from '../src/model.js';
import { decodeCsvBytes, parseDiario, applyDiario } from '../src/diario.js';

// A class update (CONFIG_IMPORT.md §8): one class's students, for a device that
// already has the class.

const CSV = fileURLToPath(new URL(
  '../../../docs/software/build_tool_example/20262_DCC219_TE1.csv', import.meta.url));

// The page as the professor has it after dropping one Diário on an empty page.
function fromDiario() {
  const model = { teachers: [], students: [], classes: [] };
  applyDiario(model, parseDiario(decodeCsvBytes(readFileSync(CSV))), () => 0);
  return model;
}
const update = (cls, students) => JSON.parse(buildUpdateFiles(cls, students)[0].data);
const has = (errs, part) => errs.some((e) => e.message.includes(part));

test('a Diário alone is enough: no professor needed', () => {
  const m = fromDiario();
  assert.ok(validate(m).length > 0);  // a config.tar would still need one
  assert.deepEqual(validateUpdate(m, m.classes[0]), []);
});

test('the update lists the class, and its students with their turma', () => {
  const m = fromDiario();
  const files = buildUpdateFiles(m.classes[0], m.students);
  assert.deepEqual(files.map((f) => f.name), ['update.json']);
  const u = JSON.parse(files[0].data);
  assert.equal(u.version, 1);
  assert.equal(u.class, '2026_2-DCC219');
  assert.equal(u.students.length, m.students.length);
  assert.deepEqual(u.students[0], { id: m.students[0].id, name: m.students[0].name, turma: 'TE1' });
});

test('no card, professor or setting leaks into it', () => {
  const m = fromDiario();
  m.students[0].rfid_uid = '04:A3:1B:2C';
  m.teachers.push({ name: 'P', email: 'p@x', password: '123456' });
  const u = update(m.classes[0], m.students);
  assert.deepEqual(Object.keys(u).sort(), ['class', 'students', 'version']);
  for (const s of u.students) assert.deepEqual(Object.keys(s).sort(), ['id', 'name', 'turma']);
});

test('only the students of that class', () => {
  const m = fromDiario();
  m.students.push({ id: 'other', name: 'Other', rfid_uid: '' });
  m.classes.push({ code: 'X', name: 'X', roster: [{ id: 'other', turma: '' }] });
  assert.deepEqual(update(m.classes[1], m.students).students, [{ id: 'other', name: 'Other' }]);
  assert.ok(!update(m.classes[0], m.students).students.some((s) => s.id === 'other'));
});

test('a mistake elsewhere in the page does not block it', () => {
  const m = fromDiario();
  m.students.push({ id: 'joão', name: '', rfid_uid: '' });  // in no class
  m.classes.push({ code: '', name: '', roster: [] });
  assert.deepEqual(validateUpdate(m, m.classes[0]), []);
});

// The device's limit is in bytes, and there one long name refuses the whole update.
test('an accented name counts as the device counts it', () => {
  const m = fromDiario();
  m.students.unshift({ id: 'other', name: 'Not in the class', rfid_uid: '' });
  const name = (s) => { m.students[2].name = s; return validateUpdate(m, m.classes[0]); };
  assert.deepEqual(name('x'.repeat(LIMITS.STUDENT_NAME)), []);
  assert.deepEqual(name('Ã' + 'x'.repeat(LIMITS.STUDENT_NAME - 2)), []);
  for (const bad of ['Ã' + 'x'.repeat(LIMITS.STUDENT_NAME - 1), 'x'.repeat(LIMITS.STUDENT_NAME + 1), '']) {
    const errs = name(bad);
    assert.equal(errs.length, 1, bad);
    // The page edits model.students[index], not the n-th student of the class.
    assert.deepEqual([errs[0].scope, errs[0].field, errs[0].index], ['student', 'name', 2]);
  }
  name('Ok');
  m.classes[0].roster[0].turma = 'É'.repeat(8);
  assert.ok(has(validateUpdate(m, m.classes[0]), 'turma for'));
});

test('what the device would refuse is caught here', () => {
  const cases = [
    [(m, c) => { c.code = ''; }, 'has no code'],
    [(m, c) => { c.code = 'Cálculo'; }, 'not allowed'],
    [(m, c) => { c.roster = []; }, 'has no students'],
    [(m) => { m.students[0].name = ''; }, 'has no name'],
    [(m) => { m.students[0].name = 'x'.repeat(LIMITS.STUDENT_NAME + 1); }, 'exceeds'],
    [(m, c) => { m.students[0].id = 'a,b'; c.roster[0].id = 'a,b'; }, 'not allowed'],
    [(m, c) => { c.roster.push({ ...c.roster[0] }); }, 'listed twice'],
    [(m, c) => { c.roster[0].turma = 'x'.repeat(LIMITS.ROSTER_TURMA + 1); }, 'turma for'],
    [(m, c) => { c.roster.push({ id: 'ghost', turma: '' }); }, 'unknown student'],
  ];
  for (const [breakIt, message] of cases) {
    const m = fromDiario();
    breakIt(m, m.classes[0]);
    assert.ok(has(validateUpdate(m, m.classes[0]), message), message);
  }
});
