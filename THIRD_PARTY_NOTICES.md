# Third-party notices

The root `LICENSE` applies only to the original DD1 Copilot code,
documentation, tests, scripts, and future Codex plugin files maintained in this
repository. It does not relicense third-party projects, game files, binaries,
data, trademarks, or other assets.

## Blindest Dungeon

- Upstream: <https://github.com/Vicorin/Blindest-Dungeon>
- Source baseline: v0.10, commit `8b2d11bb48067957a7b1f48dfbe62bf76142e0f4`
- License: MIT, copyright (c) 2026 Vicorin
- License added in commit `f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7`
  on 2026-10-14: <https://github.com/Vicorin/Blindest-Dungeon/blob/f9f7dacb403f6e4e5b3d568bf01c2d423e2893b7/LICENSE>
- Exact license copy: [`native/Blindest-Dungeon/LICENSE`](native/Blindest-Dungeon/LICENSE)
- Upstream statement: the v0.10 release declares the mod officially open
  source and permits anyone to inspect or modify the code in any way:
  <https://github.com/Vicorin/Blindest-Dungeon/releases/tag/v0.10>

The MIT license permits modification and redistribution of Blindest's own
source and compiled derivatives, subject to preserving the copyright and
permission notice. This supersedes the earlier missing-license restriction.
Our modified source snapshot is included under `native/Blindest-Dungeon`, with
prebuilt bridge and launcher under `native/bin`. Upstream attribution remains
separate from the root license's attribution to DD1 Copilot. Origin, source
baseline, license commit, file hashes and binaries are recorded in
`native/manifest.json`. Verification and distribution details are recorded in
[`docs/licensing/001-third-party-source-audit.md`](docs/licensing/001-third-party-source-audit.md).

### Prism speech library bundled by Blindest Dungeon

The Blindest Dungeon source tree includes Prism headers and notices under
`Source/Mod/lib/prism`. Prism identifies its own code as MPL-2.0 and records
separate notices for simdutf (Apache-2.0), Moderncom (MIT), dr_wav (public
domain option), Djinni (Apache-2.0), concurrentqueue (simplified BSD), and
{fmt} (MIT). These notices cover those components only and do not supply a
license for Blindest Dungeon's own code. The full Prism `NOTICE` and `LICENSES`
are preserved at `native/Blindest-Dungeon/Source/Mod/lib/prism`. The unchanged
Prism 0.18.2 release DLL matches the official Windows x64 release; its original
source archive is included as `native/prism-source-v0.18.2.tar.gz` and is also
available from <https://github.com/ethindp/prism/releases/tag/v0.18.2>.
`native/bin/DD1-THIRD-PARTY-NOTICES.txt` contains the MIT license, all bundled
Prism license texts and the Prism source-availability notice for installation
alongside the binaries. These component licenses remain applicable; the
distribution as a whole is not relabeled exclusively MIT.

## Darkest Dungeon Save Editor

- Upstream: <https://github.com/robojumper/DarkestDungeonSaveEditor>
- License: MIT, copyright (c) 2018 robojumper

The editor and its JAR are not distributed by this repository.

## DarkestDungeonBot

- Upstream: <https://github.com/kgleken/DarkestDungeonBot>
- License: MIT, copyright (c) 2020 kgleken

This project was used as a design reference. Its source is not distributed by
this repository.

## darkest-dungeon-mcp

- Reference commit: `4eea9d6a0e875a7095e130e44adbecce6ad33b68`
- Original source, tests, configuration, and documentation: ISC, copyright (c)
  2026 darkest-dungeon-mcp contributors
- Wiki-derived knowledge data: CC BY-NC-SA 4.0

The wiki-derived knowledge JSON is not used or distributed by DD1 Copilot.
The reference repository remains outside the public repository.

## JavaScript build and runtime dependencies

The source repository declares, but does not vendor, these npm packages.
The generated local plugin package bundles the production dependency graph
selected by `package-lock.json`, currently `@modelcontextprotocol/server`,
`@modelcontextprotocol/core`, `@opentelemetry/api` and `zod`, with each package's original license
file, notices and README intact. Development tools are excluded from the plugin.

- `@modelcontextprotocol/server` and `@modelcontextprotocol/core`: npm metadata
  identifies MIT, but the installed 2.1.0 LICENSE describes an Apache-2.0/MIT
  transition and CC-BY-4.0 for documentation; the full bundled license controls
- `@opentelemetry/api`: Apache-2.0
- `zod`: MIT
- `@types/node`: MIT
- `tsx`: MIT
- `typescript`: Apache-2.0

Their own license texts and notices apply when npm installs them. The root MIT
license does not relicense those packages. `package-contents.json` records the
locked dependency versions, package metadata licenses, integrity strings, and
the SHA256 of every packaged file. Its metadata license labels are not a
replacement for the original license texts.

## Game ownership and affiliation

Darkest Dungeon and its game data, names, and trademarks belong to their
respective owners. DD1 Copilot is an unofficial project and is not
affiliated with or endorsed by Red Hook Studios or the upstream projects named
above.

## Optional macOS save reader

The local build script downloads [ddsavelib 0.1.1](https://crates.io/crates/ddsavelib/0.1.1) by robojumper (MIT OR Apache-2.0), verifies its checksum and removes two obsolete Rust feature gates in the build directory. This repository does not include the crate, a decoder binary, or any game assets.
