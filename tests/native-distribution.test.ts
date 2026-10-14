import assert from 'node:assert/strict';
import { cp, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { tmpdir } from 'node:os';
import test from 'node:test';
import { verifyNative } from '../scripts/native-manifest.mjs';

test('complete public native distribution contains corresponding source and original licenses', async () => {
  const receipt = await verifyNative();
  assert.equal(receipt.nativeSources, 59);
  const upstream = await readFile('native/Blindest-Dungeon/LICENSE', 'utf8');
  assert.match(upstream, /Copyright \(c\) 2026 Vicorin/u);
  assert.equal(upstream, await readFile('docs/licensing/licenses/Blindest-Dungeon-MIT.txt', 'utf8'));
  const notices = await readFile('native/bin/DD1-THIRD-PARTY-NOTICES.txt', 'utf8');
  assert.ok(notices.includes(upstream));
  assert.match(notices, /prism-source-v0\.18\.2\.tar\.gz/u);
  assert.match(notices, /Mozilla Public License/u);
  const manifest = JSON.parse(await readFile('native/manifest.json', 'utf8'));
  assert.ok(manifest.files.some((file: { path: string }) => file.path === 'prism-source-v0.18.2.tar.gz'));
  assert.doesNotMatch(JSON.stringify(manifest), /C:\\\\Users\\\\|\.local\.json|\[conflicted\]/u);
});
for (const scenario of ['source_changed', 'binary_changed', 'missing_notice'] as const) {
  test(`native package rejects altered publication contents: ${scenario}`, async t => {
    const temp = await mkdtemp(join(tmpdir(), 'dd1-native-'));
    t.after(() => rm(temp, { recursive: true, force: true }));
    const directory = join(temp, 'native'); await cp('native', directory, { recursive: true,
      filter: (path: string) => !/(?:^|[\\/])build(?:[\\/]|$)/u.test(path) });
    if (scenario === 'source_changed') await writeFile(join(directory, 'Blindest-Dungeon/Source/Mod/src/dllmain.cpp'), 'modified');
    if (scenario === 'binary_changed') await writeFile(join(directory, 'bin/ddaccess.dll'), 'modified');
    if (scenario === 'missing_notice') await rm(join(directory, 'bin/DD1-THIRD-PARTY-NOTICES.txt'));
    await assert.rejects(verifyNative(directory), /differs from manifest/u);
  });
}
