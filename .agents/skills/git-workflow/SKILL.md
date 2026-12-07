---
name: git-workflow
description: Use when committing, branching, or preparing changes for review in this repo.
---

# Git workflow

- Work on a feature branch: `git switch -c fix/<short-topic>`.
- Commit small, focused changes. Message format: `area: imperative summary` (for example `gfx: handle swapchain recreate on resume`).
- Before committing: build passes, `git diff --stat` reviewed, no generated or binary files, no secrets.
- Never force-push, rewrite shared history, or delete branches unless the user asks.
- Stage specific paths. Do not run `git add -A` blindly.
- Summarize what changed, how it was verified, and what is still untested.
