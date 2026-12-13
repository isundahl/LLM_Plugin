# Player-floor and delayed backup integration

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Local `juniper/v0.5` implementation; not a published release. Setup and behavior
are in [Scene Coordination](SceneCoordination.md#player-floor-with-an-optional-silence-backup-v05-development).

## Delivered scope

- Model-owned NPC / Player / End selection, plus an optional NPC silence backup
  only when Player owns the floor. Player has no animation catalog.
- Existing independent NPC reaction choices remain available. The same loaded
  model prepares the selected backup in that NPC's private character session.
- Default two-second quiet window; no backup subtitle, synthesis, face PCM, or
  speech while held. Silence/rejected capture, speech/STT reservation, fresh
  context, stop, and late-event gates are enforced by the router.
- Unpresented scene drafts have an explicit Discarded receipt. Native cancellation
  restores the pre-draft checkpoint, preserves the last real undo checkpoint,
  and retains only the verified committed KV prefix. Real player input and
  presentation that has begun cannot use this discard receipt.
- The existing scene coordinator is still opt-in. The fast factored harness
  supports the new optional choice but is not promoted to the live default.
  This does not implement A-speaking/B-preparing provisional-parent lookahead,
  silent TTS prebuffering, automatic group creation, or always-on barge-in.

## Validation

- UE Editor Development and Win64 Shipping builds passed.
- 14 focused automation checks passed, including native deferred history,
  rollback after discard, worker isolation, scene plan validation, player-floor
  delay/capture/staleness/stop boundaries, and existing group/history checks.
- Final native Gemma integration probe matched four of four intended floor
  choices and exercised two model-selected backup drafts and their cancellation.
  This is four inspected development cases, not a held-out accuracy benchmark.
- The model still nominated Ada after a personal name question, where no backup
  may be more natural. A chosen backup is not permission to invent Player's
  answer; generation is explicitly constrained to clarification/continuation.
  Broader semantic and actual-audio acceptance remain open.
- An initial probe had 3/4 intended floor choices. A longer floor-policy prompt
  regressed to 2/4 and was rejected rather than retained. Final policy keeps the
  existing floor contract and a narrower silence-backup question. These are
  prompt-development observations, not evidence of general reliability.
- The final probe's headless old-tree decisions took roughly 134..389 ms on
  local CUDA hardware. They are not the optimized factored timings, audible
  handoff measurements, or latency qualification on ordinary consumer systems.

Small local artifacts (not shipped):

- `Saved/Logs/player-floor-editor-build.log`
- `Saved/Logs/player-floor-shipping-build.log`
- `Saved/Logs/player-floor-tests.log`
- `Saved/Benchmarks/PlayerFloorBackup.json`
- `Saved/Benchmarks/PlayerFloorBackup-initial.json`
- `Saved/Benchmarks/PlayerFloorBackup-rejected-prompt.json`
- `Saved/Validation/PlayerFloorBackup-validation.log`

No new model/native artifacts, demo asset changes, commits, pushes, or uploads.
Full distribution validation checks staged structure, not clean-host BuildPlugin,
real microphone/audio/MetaHuman behavior, or previously known evaluator issues.
