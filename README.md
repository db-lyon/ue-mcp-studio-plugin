# UE-MCP Studio editor plugin

The Unreal Editor plugin for [UE-MCP Studio](https://github.com/db-lyon/ue-mcp-studio): the toolbar button and Tools menu entry that open Studio, the UE-MCP Studio tab that holds docked Studio and the setup page, the native calls the setup page uses, and the launch of the project's [ue-mcp](https://github.com/db-lyon/ue-mcp) daemon. On first start the UE-MCP Studio tab lists what the plugin installs and where: the bridge plugin, the ue-mcp server from npm, the Studio extension and Studio's window app. Nothing installs or downloads until you give consent there. Free and open source under the MIT license.

## Install

Unreal Engine 5.7, 5.8 and 5.9 on Windows, with [Node.js](https://nodejs.org) installed.

1. Download `UE_MCP_Studio-<version>-UE<engine>-Win64.zip` for your engine from the [latest release](https://github.com/db-lyon/ue-mcp-studio-plugin/releases/latest).
2. Unzip it into your project's `Plugins/` folder, so that `Plugins/UE_MCP_Studio/UE_MCP_Studio.uplugin` exists.
3. Open the project and open Studio from the toolbar button or **Tools > UE-MCP Studio**.

Studio runs in its own window, a separate process, so it keeps working while the editor is busy. **Dock in editor** (in Studio's header, or the UE-MCP Studio tab before Studio runs) shows it in the editor's **UE-MCP Studio** tab instead, beside Details by default: the window stays its own process and is held over the tab, following it as it moves, resizes, floats or goes behind another tab. **Open as window** brings it back out. The choice is kept per project, and when the tab is part of your saved layout Studio appears in it on editor start.

Until Studio can run, the UE-MCP Studio tab shows the setup page, then the state of the editor, the daemon and updates.

The **Updates** card under Studio's **Settings > General** keeps the plugin, the Studio extension and ue-mcp current with one button.

## Layout

- `StudioHost/Plugins/UE_MCP_Studio/` - the plugin.
- `StudioHost/` - the project used to build it.
- `scripts/release.mjs` - builds the plugin for each engine and publishes a release with every engine's zip and `plugin.json`, the manifest Studio's updater reads.
- `scripts/setup-preview.mjs` - serves the setup page at http://localhost:5180 with a fake editor binding and a scenario and theme picker, so every step can be seen without an editor. `?page=tools` (or project, native, context, clients, agent, review) opens a setup page directly. `--project <.uproject>` uses that project's real `ue-mcp init --dry-run` plan.
- `scripts/setup-page.test.mjs` - walks the setup page in jsdom with the same fake binding: `node --test scripts/setup-page.test.mjs`, with jsdom from `npm i --no-save jsdom` or `NODE_PATH`.

## Releasing

Bump `VersionName` (and `Version`) in `UE_MCP_Studio.uplugin`, commit, then:

```
node scripts/release.mjs --publish --notes-file notes.md
```

`--engines` defaults to `5.7,5.8,5.9`. `--publish` refuses to publish without a zip for each engine in that list, and checks no engine outside it, so a narrowed `--engines` publishes a release without the other engines' zips.

When nothing under the plugin's `Source` changed since the last published release, the descriptor changed only in `Version` and `VersionName`, and that release's zip was built on the engine build installed here, each engine's zip reuses that release's binaries with this tree's descriptor, `Resources` and `Content`. Otherwise, or with `--rebuild`, RunUAT BuildPlugin compiles each engine from `C:/Program Files/Epic Games/UE_<engine>` and fails on any compiler warning in the plugin's own sources. `plugin.json` records the engine BuildId of each zip, and `--publish` refuses a zip built on an engine older than the release build (5.9.0, BuildId 61469031, for UE 5.9). A stable version is published as the latest release, which Studio's updater follows; a prerelease is published beside it and never becomes latest.
