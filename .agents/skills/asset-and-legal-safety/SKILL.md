---
name: asset-and-legal-safety
description: Use before committing, adding files, or writing documentation. Prevents copyrighted game data, keys, or secrets from entering the repo.
---

# Asset and legal safety

- The repo must contain only original code and tooling. NEVER commit game executables, archives, textures, audio, extracted shaders, decrypted binaries, console keys, or disc contents.
- Game files are supplied by the user at runtime from a copy they own. Code reads them from a user-chosen path or app storage.
- Before `git add`, run `git status` and check for large or binary files. Add patterns to `.gitignore` (for example `*.arc`, `*.bin`, `*.exe`, `*.dll`, `assets/game/`).
- Do not paste proprietary decompiled output or long game-derived listings into issues, docs, or commits.
- Never commit API keys, keystores, or `local.properties`.
- If unsure whether a file is safe, leave it out and ask the user.
