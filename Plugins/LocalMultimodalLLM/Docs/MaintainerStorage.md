# Maintainer storage policy

Large source builds and release copies are temporary work, not permanent
backups. Before a large operation run:

```powershell
& .\Plugins\LocalMultimodalLLM\Scripts\CheckMaintainerStorage.ps1
```

The read-only guard stops new assembly/rebuild operations when Git LFS scratch
exceeds 2 GiB, native workspaces exceed 12 GiB, or release/validation staging
exceeds 20 GiB. The output volume must have the operation's estimated footprint
plus a 20 GiB reserve. These are local maintenance budgets, not runtime limits.
They are checked before operations, not enforced as an OS disk quota. External
tools and Unreal itself can still create data; investigate any unexpected growth.
The guard does not delete anything and does not scan model weights or demo
assets. `Saved/PreservedReleases` is intentionally outside the scratch budget.

## Keep only what serves a purpose

- Use one owned llama.cpp source/build workspace, with incremental Ninja builds
  in `b/`, and one final matching runtime stage. Do not create full build trees
  per benchmark. The rebuild script refuses a second revision workspace until
  the previous workspace has been reviewed.
- Keep one known-good ABI rollback. Reinstalling an identical staged artifact
  set is a no-op; a changed set refuses to create another rollback while one is
  retained. Review it explicitly before the next upgrade. A rollback requires
  matching adapter source and a subsequent Unreal rebuild.
- Use one clean compile/validation stage per task. Keep the small results/logs
  after validation; review failed stages rather than copy them wholesale.
- Keep canonical model weights in `Models`, native distributables in
  `Source/ThirdParty`, and published archives/checksums in
  `Saved/PreservedReleases`. Do not clone those into every test project.
- Core/Fab release preparation excludes CUDA and automation tests before
  copying. Full-profile compile tests still need their genuine runtime DLLs.
- Fab assembly verifies every ZIP entry against the source stage, then removes
  only the staging tree it just created. `-KeepStaging` retains it when a clean
  compile gate is required. Archives, hashes and submission records remain.
  Errors preserve the stage for diagnosis. No old release is deleted automatically.

Do not use NTFS hard links for mutable build outputs or ABI rollback files:
overwriting either name could modify both. A genuine isolated compile gate
justifies one copy, not an unlimited family of copies.

## Identifier-named Unreal assets

Files under `Content/__ExternalActors__` and `Content/__ExternalObjects__` are
the level's external actor/object packages. Their opaque filenames are normal,
and deleting them can remove scene content. Do not identify garbage by filename
alone. Generated staging copies may contain the same assets, but the original
`Content` tree is protected. Unreal caches, autosaves and staged copies must be
distinguished from authored assets before cleanup.

## Git LFS scratch

Do not repeatedly run full `git status`/diff scans while native payloads are
being replaced or a previous Git operation is active. LFS clean filters may
hash large working DLLs; aborted operations can leave temporary copies. Stop
and inspect `.git/lfs/tmp`, file locks and Git processes if scratch grows.
Never remove active locks or scratch files. `.git/lfs/objects`, `.git/objects`,
refs and history are not disposable caches.

After the October 2026 cleanup, a controlled `git status` completed successfully
and left zero scratch files. The earlier runaway growth is not reproducible in
that check; a stale index lock and interrupted operations were observed, but
the precise cause was not proven in that check.

On October 16, app-owned read-only DLL diffs were repeatedly observed alongside
LFS temporary-file growth. Killing those scans contains immediate work but can
itself strand in-progress clean-filter scratch; it is not a permanent repair.
After explicit owner approval and checking no Git/LFS process owned it, the
zero-byte October 13 index lock was quarantined in Saved/Maintenance and index
file metadata refreshed. Staged paths, modes and blob IDs remained unchanged.
Modified native payloads still differ from the index; this repair does not
stage them, hide them with assume-unchanged, or disable the LFS clean filter.
Observe normal completed scans before claiming the disk-growth problem is
resolved. These guards catch accumulation before large maintainer work, not
every possible Git/client issue.

On October 17, scratch again accumulated during repeated app-owned native DLL
diffs. After process inspection, only old exclusively unlocked scratch was
removed. With explicit owner approval, 50 native files were SHA-256 verified
against the revision-owned stage, and those files plus their hash manifest were
staged (no commit/push). A separate old zero-byte unlocked index lock was
quarantined first; a safety index was retained and unrelated staged entries
were verified unchanged. Scratch then remained around 0.77 GiB across multiple
builds instead of repeatedly growing by tens of GiB. This is observed containment,
not proof that the client cancellation/clean-filter behavior is repaired. Do not
automatically stage arbitrary user work, hide changes, disable LFS, or delete its
object store as a workaround. Live or locked scratch remains protected.

After validation, a second exclusive-unlocked cleanup left zero LFS scratch.
One controlled native-only working/index diff completed in 38 ms without
generating more scratch. The open SGE editor was left running throughout;
the verified artifacts are staged only, not committed or pushed.
