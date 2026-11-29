# Grimvault — Workspace Notes for Antigravity

This repository contains two subprojects:
- `GrimVault/` — Unreal Engine 5.8 game (skills: `build-game`, `character`, `enemy-ai`, `tile-texture`; design docs in `GrimVault/Docs/player_mechanics.md` and `GrimVault/Docs/enemy_ai.md`)
- `DungeonGenerator/` — TypeScript/Tauri level generator & UE plugin (skills: `design-level`, `verify-project`). When working under `DungeonGenerator/` from the repository root, also read `DungeonGenerator/CLAUDE.md`.

## Running Shared Claude Code Skills from Antigravity (Windows)

- **PowerShell vs. Git Bash:** Antigravity's shell is PowerShell, and bare `bash` resolves to WSL on this machine. Whenever a skill specifies **Bash** (such as Unreal `Build.bat`, `UnrealEditor-Cmd.exe -script=...`, or `MSYS_NO_PATHCONV=1`), invoke Git Bash explicitly:
  ```powershell
  & "C:\Program Files\Git\bin\bash.exe" -c '<command>'
  ```
  Always run these Git Bash invocations with `BypassSandbox: true`. Inside the sandbox, MSYS2 fails with `NtCreateDirectoryObject(\BaseNamedObjects\msys-2.0S5-...): 0xC0000022` (access denied) and `bash.exe` aborts immediately.
- **Dungeon MCP tools (`design-level`):** The plugin in `.agents/plugins/dungeon/` exposes the `DungeonGenerator` MCP tools lazily under server name `dungeon_dungeon` (read schemas in `<appDataDir>\mcp\dungeon_dungeon\` and invoke via `call_mcp_tool`).
- **Tool names:** References in skills to Claude's `Read` tool map to `read_file` (which supports images); references to the "session scratchpad" map to the conversation's `scratch/` directory in the artifact directory.
- **Blender & Meshy skills:** When `character` or `tile-texture` references `~/.claude/skills/blender/scripts/...` or the Meshy skill, use Antigravity's global `blender` skill (`C:\Users\sebsz\.gemini\config\skills\blender\scripts\`, readable inside the sandbox) and `meshy-3d-generation` skill (run authenticated/network `meshy` commands with `BypassSandbox: true`).
