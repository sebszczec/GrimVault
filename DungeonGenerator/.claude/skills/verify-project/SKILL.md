---
name: verify-project
description: Run the Dungeon Generator project's checks (build, tests, Python importer tests, desktop build) and report results. Use after changing code in packages/, apps/ or unreal/, or when the user asks to check, verify, test or build the project.
---

# Verify the project

Run from `DungeonGenerator/` (the git repository root is one level up, `Grimvault/`, and also
holds the GrimVault Unreal project). Use PowerShell on this machine, and put Node on PATH first:

```
$env:Path = "C:\Program Files\nodejs;$env:APPDATA\npm;$env:USERPROFILE\.cargo\bin;" + $env:Path
```

## Choose the checks

| Changed | Run |
|---|---|
| `packages/core`, `packages/cli`, `packages/mcp`, `apps/editor` | `pnpm build`, then `pnpm test` |
| `apps/editor` UI or anything the desktop app shows | also `pnpm desktop:build` |
| `unreal/python` | `python -m unittest discover -s unreal/python -p "test_*.py"` |
| `GrimVault/Plugins/DungeonLoader` (C++) | the GrimVault editor build, which compiles the plugin (see below) |
| Docs only | nothing |

Run the checks in this order and stop at the first failure.

1. `pnpm build`
2. `pnpm test`
3. Python tests (if `unreal/python` changed)
4. `pnpm desktop:build` (if the editor or desktop app changed; slow on the first run)
5. GrimVault editor build (if `GrimVault/Plugins/DungeonLoader` changed). The Unreal editor must be closed
   (`tasklist | grep -i UnrealEditor`). Run from Bash; it ends with `Result: Succeeded`:
   ```
   "/c/Users/sebsz/Epic Games/UE_5.8/Engine/Build/BatchFiles/Build.bat" GrimVaultEditor Win64 Development \
     "-Project=C:/Users/sebsz/source/repos/Grimvault/GrimVault/GrimVault.uproject" -WaitMutex -NoHotReloadFromIDE
   ```
   This only proves it compiles; the plugin has no automated tests. Behaviour needs Play in the editor.

## Reporting

- Give each check's pass or fail, and the test counts from Vitest.
- On failure, quote the first error with its file and line, then stop. Do not
  report success for a step that did not run.
- Say clearly what was not checked (for example how the plugin behaves in game, or manual
  checks in the editor window).

## Known gotchas

- `pnpm build` skips the desktop app on purpose; the desktop release bundle is
  `pnpm --filter @dungeon/desktop bundle` and is slow.
- The desktop exe embeds the editor build, so rebuild it after editor changes.
- The MCP server and CLI read compiled files in `dist/`; rebuild after changing them,
  and restart the MCP server to load the new build.
- Run `pnpm` from PowerShell. In Git Bash the npm shims (`pnpm`, `npx`) fail with
  `Cannot find module ...`. From Bash, use `node_modules/.bin/vitest run` and
  `node_modules/.bin/tsc --noEmit -p <package>` instead.
- `pnpm build` type-checks sources only. Test files under `test/` are not type-checked
  by anything, so a type error there will not fail a check.
- Each package's `.tsbuildinfo` lives in its `dist/`, so deleting `dist/` forces a full
  rebuild. If a build ever "succeeds" without writing `dist/`, look for a stray
  `tsconfig.tsbuildinfo` next to a tsconfig and delete it.
- Python tests leave `unreal/python/__pycache__/`; it is git-ignored.
- Test counts change over time. Report the numbers Vitest prints; do not compare them with a number written in the docs.
