# DD1 Copilot

[简体中文](README.md) | English

**A Codex plugin and MCP bridge that lets AI agents play Darkest Dungeon 1, with live game state, verified actions, and persistent campaign memory.**

The AI makes the strategic decisions: town management, party preparation, routes, supplies, and every combat action. DD1 Copilot provides the relevant facts, executes semantic actions, waits for game results, and verifies their effects. It also maintains hero profiles, expedition records, and AI-authored reviews across sessions.

Connect an external AI client such as Codex to make decisions. The project supplies the game interface and execution layer; it does not include a built-in combat strategy or an independently running AI player.

## Requirements

- Windows and Node.js 24 or newer.
- Your own installation of Darkest Dungeon 1 and a save you intend to use.
- Codex for the packaged plugin, or an MCP client for the standalone servers.
- MSVC C++ build tools and the Windows SDK only if you rebuild the native DLL and launcher. Prebuilt native components are included.

The game itself, saves, local settings, logs, and campaign databases are not distributed. Optional save decoding requires a separately supplied DDSaveEditor JAR and Java; normal gameplay observations do not depend on it.

## Quick start

Clone this repository, open PowerShell in its root directory, and close the game before installing native files. Replace the example paths with your own game directory and save directory.

```powershell
npm ci
npm run native:verify
.\scripts\install-native.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64' -CheckOnly
.\scripts\install-native.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64'
npm run plugin:package
.\scripts\configure-plugin.ps1 -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64' -SaveDirectory 'C:\your-save\profile_2' -CampaignId 'my-campaign'
.\scripts\install-plugin.ps1
```

`-CheckOnly` verifies the native package and installation target without copying files. Installation backs up existing files, verifies replacements, and includes third-party notices. It does not launch the game.

Refresh or restart Codex after installing the plugin. Launch the game with:

```powershell
.\start_dd1_agent.cmd -GameDirectory 'C:\your-game\DarkestDungeon\_windows\win64'
```

Enter the save you configured, then ask the AI to inspect the campaign, explain its key decisions, and continue playing. Starting the game through this script enables the command pipe and disables speech for that session.

For an existing local setup, `scripts/configure-plugin.ps1 -FromProject` imports `launcher.local.json` and `memory.local.json`. If the current chat has not discovered the plugin tools after a refresh, open a new chat.

A prebuilt plugin ZIP is also available in [artifacts/](artifacts/README.md). Extract its `dd1-copilot/` directory to `build/dd1-copilot/`, then configure and install it as above instead of running `plugin:package`.

Detailed installation, rebuild instructions, and provenance are in the [complete repository guide](docs/architecture/008-complete-public-repository.md) (Chinese).

## How it works

```text
AI client: strategy and decisions
    |
Copilot MCP: observations, action validation, execution, verification, memory
    |
Named pipe commands -> native bridge on the game thread
    |
Game state and events -> local debug log -> parsed state and compact updates
```

The native bridge is based on the modified [Blindest Dungeon](https://github.com/Vicorin/Blindest-Dungeon) accessibility mod. It reads game memory and invokes supported internal functions on the game thread. Some operations retain guarded input compatibility paths; the project does not claim that every action uses a native function.

Most observations come from the bridge's local log, including explicit read-only memory snapshots. Save decoding is a separate, on-demand information source, not an extra read performed on every query.

Copilot turns these observations into compact state, relevant changes, available actions, and explicit results. A queued command is not treated as proof that its intended game effect happened.

## Current capabilities

- Town observations and supported building, recruitment, upgrade, and treatment workflows.
- Party preparation, quest selection, supplies, and trinket advisories using live IDs.
- Combat actions using actor GUIDs, skill element IDs, and target GUIDs, with result verification and turn handoff.
- An initial map baseline followed by location and visited-area updates. The AI chooses routes.
- Corridor traversal, room objects, traps, curios, loot, inventory, food, torchlight, and supported camping actions.
- Experimental Butcher's Circus preparation and combat interfaces.
- Hero profiles, expedition facts, action receipts, and AI reviews stored in a save-bound SQLite database, with Markdown exports.

Read the [changelog](CHANGELOG.md) for implementation and validation history (Chinese).

### Validation status and limits

Version **0.2.5** includes the modified native source, build dependencies, prebuilt binaries, and plugin package. The release passed TypeScript checking and compilation, native DLL/launcher compilation, **165 automated tests**, and native manifest verification from a clean export.

These checks do not establish that every interface has been validated in a live campaign:

- Town current HP is explicitly unverified (`currentHpVerified=false`). A town `1/max` reading must not be interpreted as near death or full health; previous expedition HP is historical.
- Native trinket equip/unequip is implemented with hero-slot and inventory reconciliation. Stat refresh and persistence after reloading still require live testing. These actions currently require the supported Steam build, single-item stacks, an empty destination slot when equipping, and verified inventory space when unequipping.
- New Circus combat interfaces still require practice-match validation. Available actions depend on the observed context and native capabilities.

The integration release did not launch or operate the game. Details: [project audit](docs/experiments/026-project-audit.md), [health and equipment contract](docs/architecture/007-equipment-and-health.md), and [public integration record](docs/experiments/027-complete-public-integration.md) (Chinese).

## Copilot MCP tools

| Tool | Purpose |
|---|---|
| `get_state` | Current decision context, relevant facts, and available actions |
| `get_tactical_state` | Combat skills and dynamic unit state, with profile/history updates as needed |
| `refresh_state` | Request a fresh read-only snapshot for reconciliation |
| `act` | Execute an AI-selected semantic action and verify its result |
| `get_briefing` | Summarize recent or session actions |
| `get_campaign_resume` | Retrieve persistent campaign context and pending reviews |
| `get_hero_memory` | Expand one hero's profile and history by stable GUID |
| `record_reflection` | Store an AI-authored review or plan with evidence revisions |
| `export_campaign_journal` | Export campaign records and reflections to Markdown |

### Observation and action loop

1. Start with `get_campaign_resume` and `get_state(mode="compact")`.
2. Use `get_state(mode="delta", afterRevision=...)` for updates and `get_tactical_state` for combat. A full diagnostic view is available through `mode="full"`.
3. Make a decision using current IDs and call `act` with the exact `expectedRevision`, a unique `requestId`, and an action. A short `rationale` can explain the choice.
4. Use the returned next decision or state. Combat actions normally wait through animations and enemy turns until another controllable decision or combat end. The default 30-second handoff limit is a timeout ceiling, not a fixed delay.
5. On an uncertain result, refresh and reconcile before acting again. Do not blindly replay a command that might already have executed. Reusing an identical request ID retrieves its recorded result; changing the action or revision requires a new ID.

Semantic actions cover town locations, treatment, quest and party preparation, supplies, trinkets, exploration, interactions, loot, inventory, camping, combat, and results. Use the live tool schema and returned action options for exact parameters. The authoritative schema is [action-schema.ts](src/copilot/action-schema.ts); the [ID action contract](docs/architecture/003-id-action-contract.md) provides additional context in Chinese.

## Campaign memory and save binding

Bind the intended save before playing. The plugin stores settings outside its install cache, so updating the plugin does not remove the campaign database. By default, campaign databases live under:

```text
%LOCALAPPDATA%\DD1AgentBridge\campaigns\<campaignId>\campaign.sqlite
```

The binding registry and database associate a campaign with its configured save directory. Switching saves requires the matching configuration and a Copilot restart; the bridge does not yet provide a verified automatic running-save identity.

Stored records distinguish four sources: the game's own save, factual Copilot records, AI-authored reflections, and temporary bridge/decoder telemetry. Raw diagnostic noise is not copied wholesale into long-term memory. Journal export includes a separate `reflections.md`.

See [storage and retention](docs/architecture/005-storage-and-retention.md) for backup, binding, and maintenance details (Chinese).

## Standalone development tools

### Run Copilot without the packaged plugin

Configure the save in a local `memory.local.json`, or set `DD1_SAVE_DIR` explicitly. An isolated test can use an explicit `DD1_CAMPAIGN_ID`; normal plugin operation requires a real save directory.

```powershell
$env:DD1_SAVE_DIR = 'C:\your-save\profile_2'
$env:DD1_BLINDEST_LOG = 'C:\your-game\DarkestDungeon\_windows\win64\ddaccess-debug.log'
$env:DD1_COMMAND_PIPE = '\\.\pipe\dd1-agent-bridge'
npm run copilot
```

`npm run copilot:live` provides a persistent JSON-line debugging session after `npm run build`. Stop the controlling session before another client sends game commands. MCP initialization and tool discovery do not take command ownership; the first game command claims control for that session.

### Lower-level Game MCP

```powershell
$env:DD1_BLINDEST_LOG = 'C:\your-game\DarkestDungeon\_windows\win64\ddaccess-debug.log'
npm run mcp
```

Its tools are `get_state`, `get_events`, `get_save_snapshot`, `send_command`, and `health`. `send_command` reports transport receipts only; the Copilot layer performs semantic result verification. `get_events` retains raw log records, while Copilot filters and compacts them for model use.

For optional save checkpoints, supply `DD1_SAVE_DIR`, `DD1_SAVE_EDITOR_JAR`, and `DD1_JAVA_EXECUTABLE`. Only an explicit save snapshot request invokes the decoder.

### Inspect logs

```powershell
npm run analyze:log -- .\fixtures\captures\<session>\ddaccess-debug.log
npm run observe:log -- 'C:\your-game\DarkestDungeon\_windows\win64\ddaccess-debug.log'
```

Add `--from-start` to replay the existing log before tailing new records.

## Build and verify

```powershell
npm ci
npm run typecheck
npm run build
npm test
npm run native:verify
```

To rebuild the native DLL and launcher with MSVC:

```powershell
npm run native:build
```

The build updates the native package and its source/file manifests without deploying it to the game. Install explicitly with `scripts/install-native.ps1` afterward. The public repository is sufficient for the project's source and native build dependencies; the old private snapshot is not a runtime or build requirement.

## License and attribution

- Original DD1 Copilot code, tests, scripts, and documentation use the root [MIT license](LICENSE).
- Modified Blindest Dungeon source and compiled derivatives retain **Vicorin's MIT license**, added upstream on October 14, 2026. Its original license is included at [native/Blindest-Dungeon/LICENSE](native/Blindest-Dungeon/LICENSE).
- Prism 0.18.2 retains **MPL-2.0** and its bundled dependency notices. The native package includes the corresponding source archive, original license texts, and notices installed alongside the binaries.
- npm dependencies retain their original licenses. The optional save decoder and reference projects have their own terms.

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the complete attribution and distribution boundaries. Game files, data, names, and trademarks remain with their respective owners. DD1 Copilot is an unofficial project and is not affiliated with or endorsed by Red Hook Studios or the upstream projects.

## Further documentation

Most implementation and experiment documents are currently in Chinese:

- [Complete installation and build](docs/architecture/008-complete-public-repository.md)
- [Codex plugin configuration](docs/architecture/006-codex-plugin.md)
- [Runtime structure](docs/architecture/004-runtime-structure.md)
- [Storage and retention](docs/architecture/005-storage-and-retention.md)
- [Game MCP protocol](docs/protocol/game-mcp-v1.md)
- [Copilot protocol](docs/protocol/copilot-v1.md) — includes historical examples; use the current tool schema for exact actions.
- [Changelog](CHANGELOG.md)
