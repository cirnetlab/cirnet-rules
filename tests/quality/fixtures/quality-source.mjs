import assert from 'node:assert/strict';
import test from 'node:test';
import { answer } from '../src/calc.mjs';

test('fixture answer is a bounded integer', () => {
  assert.ok(Number.isInteger(answer) && answer >= 40 && answer <= 50);
});
