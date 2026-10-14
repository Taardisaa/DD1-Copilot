import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { copyFile, mkdir, mkdtemp, readFile, readdir, rm, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { tmpdir } from 'node:os';
import test from 'node:test';

for (const scenario of ['preview', 'fresh', 'existing'] as const) {
  test(`native installer supports ${scenario} game directories without launching a game`, { skip: process.platform !== 'win32' }, async t => {
    const root = await mkdtemp(join(tmpdir(), 'dd1-install-'));
    t.after(() => rm(root, { recursive: true, force: true }));
    const scripts = join(root, 'scripts'); const game = join(root, 'game'); const bin = join(root, 'native/bin');
    for (const directory of [scripts, game, bin]) await mkdir(directory, { recursive: true });
    await copyFile('scripts/install-native.ps1', join(scripts, 'install-native.ps1'));
    await copyFile('scripts/resolve_game_directory.ps1', join(scripts, 'resolve_game_directory.ps1'));
    // The installer is tested with a successful verifier stub; real source/DLL
    // validation and tampering are exercised in native-distribution.test.ts.
    await writeFile(join(scripts, 'native-manifest.mjs'), 'console.log(JSON.stringify({ok:true}));');
    await writeFile(join(game, 'Darkest.exe'), 'dummy game marker; never executed');
    const names = ['ddaccess.dll', 'DarkestAccess.exe', 'prism.dll', 'DD1-THIRD-PARTY-NOTICES.txt'];
    for (const name of names) {
      await writeFile(join(bin, name), `new ${name}`);
      if (scenario === 'existing') await writeFile(join(game, name), `old ${name}`);
    }
    const env = { ...process.env }; delete env.PSModulePath;
    const result = await new Promise<{ code: number | null; output: string }>((resolve, reject) => {
      const child = spawn('powershell.exe', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
        join(scripts, 'install-native.ps1'), '-GameDirectory', game, ...(scenario === 'preview' ? ['-CheckOnly'] : [])], { env, windowsHide: true });
      let output = '';
      child.stdout.on('data', chunk => { output += chunk; }); child.stderr.on('data', chunk => { output += chunk; });
      child.once('error', reject); child.once('close', code => resolve({ code, output }));
    });
    assert.equal(result.code, 0, result.output);
    if (scenario === 'preview') assert.deepEqual(await readdir(game), ['Darkest.exe']);
    else {
      for (const name of names) assert.equal(await readFile(join(game, name), 'utf8'), `new ${name}`);
      if (scenario === 'existing') {
        const [backupName] = await readdir(join(root, 'backups'));
        for (const name of names) assert.equal(await readFile(join(root, 'backups', backupName!, name), 'utf8'), `old ${name}`);
      }
    }
  });
}
