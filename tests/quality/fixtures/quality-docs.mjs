import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import test from 'node:test';

test('fixture guide has the expected heading', () => {
  const guide = readFileSync(new URL('../docs/guide.md', import.meta.url), 'utf8');
  assert.ok(guide.startsWith('# Quality fixture\n'));
});
