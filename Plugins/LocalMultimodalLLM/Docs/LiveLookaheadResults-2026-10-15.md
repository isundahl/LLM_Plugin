# Live lookahead integration checks — 2026-10-15

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Local `juniper/v0.5` development checks, not a published Starter release or a
held-out model-quality benchmark. Setup and limitations: [Live Lookahead](LiveLookahead.md).

Historical integration baseline: these runs predate the next-speaker exclusion
and automatic Player/spatial-context fix. Repeated same-NPC turns described
below were allowed by that older candidate policy, not an unfixable model issue.

## Actual runtime/audio matrix

Both installed models ran serially through the same transient three-NPC world,
native inference worker, native CPU Pocket voices, and procedural audio renderer.
CUDA was used for the LLM. The text-only Qwen run did not load its vision projector.
No new model weights, native DLL trees, or Unreal project copies were needed.

| Model / turn selection | Future ready before first parent PCM | Future ready during parent PCM | Interruption + fresh spoken recovery |
| --- | ---: | ---: | --- |
| Gemma `gemma-4-e2b-it-qat` / fixed | 1 | 2 | Passed |
| Gemma / model-directed | 0 | 1 | Passed |
| Qwen `qwen-3.5-4b-iq3` / fixed | 3 | 0 | Passed |
| Qwen / model-directed | 2 | 1 | Passed |

Counts include the normal conversation and the interruption setup, not just
four normal turns. A future ready before first PCM is useful early completion,
not a failure to overlap. These counts are **not latency or accuracy scores**:
generated line lengths and speaker decisions differ, and this is one fixture.
The model-directed path may select the same NPC consecutively, which deliberately
uses the sequential fallback rather than a second draft in the same session.

The tests observed actual audio-renderer sample consumption, rejected promotion
before full parent confirmation, cancelled speculative work on sustained player
activity, and observed new foreground reply PCM after interruption. The player
activity and final transcript were injected at router boundaries: this did not
test a physical microphone, STT, echo rejection, human listening quality,
MetaHuman animation, spatial attenuation, or the rendered showcase level.

## Quality findings and model choice

Both are worth keeping in the comparison. This integration run does not establish
that Qwen or Gemma is the best director. MiniCPM and Ling were not retested or
removed; they remain secondary candidates.

Gemma repeatedly selected Taro for the normal directed exchange, even though
three characters were available. Qwen selected multiple characters, but sometimes
misattributed statements or invented completed inspections/departures. Neither
model is yet qualified for authoritative world-state claims. Structural rejection
of multi-speaker scripts does not guarantee factual or character consistency.

The live conditional coordinator uses the existing bounded production coordinator,
not the separate Gemma-only presentation-first experiment. This run therefore
does not validate the experimental decision harness's earlier millisecond figures.
No speculative decoding/MTP was enabled or claimed.

## Evidence and reproducibility

The small raw reports are under the project `Saved/Benchmarks/`:

- `LiveLookahead-gemma-4-e2b-it-qat.json`
- `LiveLookahead-gemma-4-e2b-it-qat-directed.json`
- `LiveLookahead-qwen-3.5-4b-iq3.json`
- `LiveLookahead-qwen-3.5-4b-iq3-directed.json`

Maintainer wrapper: `Saved/Tools/RunLiveLookahead.ps1`. Logs:
`Saved/Logs/lookahead-final-<model>-fixed.log` and `-directed.log`.
Tests are excluded from customer staging. Native parent tests also run for both
model IDs; focused scene, presentation, group, and interruption regressions cover
the surrounding scheduler. Editor Development and game Shipping builds are the
compile gates; a clean Full-profile stage is the distribution gate. These are
focused checks, not a claim that every historical automation suite is green.

## Next manual acceptance

Enable advanced **Use Group Reply Lookahead** on the existing router, keep the
existing routed V calls, and start an explicit two/three-character group. Enable
**Use Scene Coordinator** for model-owned turns; leave it off to isolate fixed-order
handoffs. Verify real V/STT interruption, silent V hold/release, voices/lip sync,
moving a listener away, world-context changes, and manual Stop. Future TTS/PCM
is not prebuffered yet, so a gap can remain even when future text is ready.

No demo assets, published archives, cloud uploads, Git commits, or pushes were
part of these integration checks. The feature remains experimental and off by default.
