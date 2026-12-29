import { createHash } from 'node:crypto';
import { readdir, readFile, writeFile } from 'node:fs/promises';
import { resolve, relative, isAbsolute, join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const native = join(root, 'native');
const hash = data => createHash('sha256').update(data).digest('hex').toUpperCase();
const json = async path => JSON.parse((await readFile(path, 'utf8')).replace(/^\uFEFF/u, ''));
function inside(base, path) {
  const target = resolve(base, path); const rel = relative(base, target);
  if (!rel || isAbsolute(rel) || rel.startsWith('..')) throw new Error(`Invalid manifest path: ${path}`);
  return target;
}
async function inventory(directory, prefix = '') {
  const rows = [];
  for (const item of await readdir(directory, { withFileTypes: true })) {
    const path = `${prefix}${item.name}`;
    if (item.isSymbolicLink()) throw new Error(`Symlink in native distribution: ${path}`);
    if (item.isDirectory()) {
      if (['build', '.git', 'node_modules', '__pycache__'].includes(item.name)) continue;
      rows.push(...await inventory(join(directory, item.name), `${path}/`));
    } else if (path !== 'manifest.json') {
      if (/\.(?:obj|pdb|ilk|log|sqlite|db|dmp)$/iu.test(path) || /(?:\.local\.json|\[conflicted\])/u.test(path)) throw new Error(`Local artifact in native distribution: ${path}`);
      const bytes = await readFile(join(directory, item.name));
      rows.push({ path, bytes: bytes.length, sha256: hash(bytes) });
    }
  }
  return rows.sort((a, b) => a.path.localeCompare(b.path));
}
export async function verifyNative(directory = native) {
  const manifest = await json(join(directory, 'manifest.json'));
  const actual = await inventory(directory);
  if (manifest.version !== 1 || JSON.stringify(actual) !== JSON.stringify(manifest.files)) throw new Error('Native distribution differs from manifest. Build/package and verify before installation.');
  const mod = join(directory, 'Blindest-Dungeon/Source/Mod/src');
  const build = await json(join(directory, 'bin/ddaccess.build.json'));
  if (hash(await readFile(join(directory, 'bin/ddaccess.dll'))) !== build.sha256) throw new Error('DLL/build hash mismatch.');
  const sourceFiles = (await inventory(mod)).filter(file => /\.(?:cpp|h|inc)$/iu.test(file.path));
  if (sourceFiles.length !== build.nativeSources.length) throw new Error('Native source inventory mismatch.');
  const seen = new Set();
  for (const entry of build.nativeSources) {
    const path = inside(mod, entry.path.replaceAll('\\', '/')); const key = path.toLowerCase();
    if (seen.has(key) || hash(await readFile(path)) !== entry.sha256) throw new Error(`Native source/build mismatch: ${entry.path}`);
    seen.add(key);
  }
  return { ok: true, files: actual.length, nativeSources: sourceFiles.length, sha256: build.sha256 };
}
async function writeManifest() {
  const path = join(native, 'manifest.json'); const previous = await json(path);
  const files = await inventory(native);
  const build = await json(join(native, 'bin/ddaccess.build.json'));
  const result = { ...previous, version: 1, files, nativeSources: build.nativeSources,
    binaries: files.filter(file => /^bin\/.*\.(?:dll|exe)$/u.test(file.path)),
    prism: { upstream: 'https://github.com/ethindp/prism', version: '0.18.2', license: 'MPL-2.0',
      officialRelease: 'https://github.com/ethindp/prism/releases/tag/v0.18.2',
      officialAssetSha256: '31C02E3EF2260B4D3B11FB00132F8EB12BC147B5FB17031B580670B117BA7D23',
      sourceArchive: 'prism-source-v0.18.2.tar.gz' } };
  await writeFile(path, JSON.stringify(result, null, 2) + '\n');
}
if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  try {
    if (process.argv.includes('--write')) await writeManifest();
    console.log(JSON.stringify(await verifyNative()));
  } catch (error) { console.error(error.message); process.exitCode = 1; }
}
