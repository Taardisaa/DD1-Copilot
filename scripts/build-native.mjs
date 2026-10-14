import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
if (process.platform !== 'win32') throw new Error('Native compilation requires Windows and the MSVC C++ toolchain.');
const env = { ...process.env };
delete env.PSModulePath; // Let Windows PowerShell discover its own built-in modules.
const child = spawn('powershell.exe', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
  fileURLToPath(new URL('build-native.ps1', import.meta.url)), ...process.argv.slice(2)], { env, stdio: 'inherit', windowsHide: true });
child.once('error', error => { console.error(error.message); process.exitCode = 1; });
child.once('close', code => { process.exitCode = code ?? 1; });
