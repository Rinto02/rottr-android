# ReXGlue codegen in GitHub Actions

1. Create a **private** repo (e.g. `Rinto02/rottr-private`).
2. Put your game file there: `assets/default.xex` (the decrypted one is 15.8 MB, fine).
   Keep it private - never in a public repo.
3. Copy `ci/rexglue-codegen.yml` to `.github/workflows/rexglue-codegen.yml` in that repo.
4. Actions tab -> "ReXGlue codegen" -> Run workflow.
5. Result: the generated C++ is committed under `rottr/generated/default/` in the
   private repo, and the log `rottr/codegen.log` too (also an artifact).

If `rexglue init` rejects the decrypted file, put the original encrypted `default.xex`
there instead. Private repos have 2000 free Actions minutes per month; the first
run builds the tool (cached for later runs).
