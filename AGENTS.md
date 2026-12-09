# ROTTR Recompiled — Agent Instructions

**Project name:** ROTTR Recompiled  
**Repository:** `Rinto02/rottr-android`

ROTTR Recompiled is an Android-native recompilation project for *Rise of the Tomb Raider*. The project is experimental; complete game boot and gameplay are not yet verified.

## Naming rule

Always use **ROTTR Recompiled** as the project name in code comments, documentation, app-facing labels, logs, workflow names/descriptions, and future commits where a project name is needed. Never call the project “Rise Recompiled”. Use *Rise of the Tomb Raider* only when referring to the original game title. Do not rename technical identifiers, package IDs, repository paths, or binary names unless a task explicitly requires it.

## Rules for the agent
- Run the `repo-recon` skill first in a new session and keep the results in this file.
- Never add game assets, keys, or copyrighted data to git (see `asset-and-legal-safety`).
- Make small changes, build after each, and report exactly what you ran and what it printed.
- Never claim something works unless you ran it. If you cannot test on a device, say so.
- Prefer fixing root causes over adding workarounds that hide crashes.
- Follow [docs/ANDROID_COMPLETION_ROADMAP.md](docs/ANDROID_COMPLETION_ROADMAP.md) and the active ReXGlue implementation plan.

## Repo facts

- Target ABI: `arm64-v8a`; Android minimum API 28; NDK r29 / Clang 20+.
- The app uses SDL3's Android activity and loads `libmain.so`, which exports `SDL_main`.
- The active runtime is ReXGlue. Follow `docs/REXGLUE_PLAN.md` and `docs/REX_LOG.md`; do not revive obsolete DXVK/D3D9 tasks unless source evidence shows the architecture has changed.
- The guest entry point is `0x82b00790`.
- The game image is supplied by the user at `/storage/emulated/0/ROTTR/rottr.iso`; game data stays outside the repository and APK.
- Generated game code and game-derived native binaries remain in the private `Rinto02/ROTTR-PPC` repository.

## Required working loop
1. Inspect repository status, branch/head, tree, README, AGENTS.md, and relevant implementation documentation.
2. Reproduce the first failing stage and trace its exact source.
3. Make one minimal, logically isolated change.
4. Show the exact diff and identify every changed file.
5. Run relevant tests/builds and quote real output. Mark anything not run as **not run**.
6. For Android runtime changes, install and test on a device and inspect a fresh log. CI success is not runtime proof.
7. Report root cause, files changed, commands/results, CI result, device evidence, and remaining blockers.
8. Never mark a milestone complete without its acceptance evidence.
