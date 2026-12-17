# Offline three-character Gemma experiment

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This is a maintainer-only v0.5 development experiment, not a released feature
or a replacement for the user guide. It changes no live-router behavior,
character assets, model weights, or production prompt defaults.

Read the [2026-10-11 findings and implementation decision](ThreeWayGemmaResults-2026-10-11.md)
before treating an Automation pass as model-quality qualification.

## Reproduce

Build the Editor target, close the editor, and run:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  '.\LLM_Plugin.uproject' -unattended -NullRHI -nosplash -NoSound `
  -DDC-ForceMemoryCache -LocalLLMRunThreeWay `
  '-ExecCmds=Automation RunTests LocalMultimodalLLM.Experiments.ThreeWayGemma;Quit' `
  '-TestExit=Automation Test Queue Empty'
```

Without `-LocalLLMRunThreeWay`, this opt-in experiment reports that it was not
requested and performs no model inference. Do not count that skipped run as a
quality pass. Test source lives under `Private/Tests` and is excluded from
customer release staging and Shipping code. Generated JSON and transcripts
live under `Saved/Benchmarks/ThreeWayGemma`, outside Git/release payloads.

For a quicker actual-backend regression after transcript changes, add
`-LocalLLMThreeWayRuntimeOnly` alongside `-LocalLLMRunThreeWay`. It runs just
the 12-turn native lane using batch shared receipts, not the compact layout,
free-conversation, or director comparisons. The report labels this scope;
do not interpret missing comparison fields as zero findings or cache metrics.

## Experiment design

- The actual Starter `gemma-4-e2b-it-qat` GGUF and pinned native runtime.
- One loaded model at a time; 8192-token context, 128 generated-token ceiling.
- Seeds 42 and 73, with equal per-turn seeds across prompt-order configurations.
  Native integration uses fixed seed 42 and its normal backend sampler.
- Three deliberately distinct fictional characters: Ada (mail clerk), Taro
  (ferry mechanic), and Mina (botanical courier). Each gets only its own
  private code/profile and its own filtered hearing history.
- Three compact prompt layouts: character-first, shared-first, and shared-first
  plus an identity reminder at the current generation boundary.
- Two format lanes: the current runtime's low-level template/plain-text fallback,
  and explicit Gemma 4 native text-turn tokens. The latter follows
  [Google's Gemma 4 formatting documentation](https://ai.google.dev/gemma/docs/core/prompt-formatting-gemma4).
- Twelve controlled turns per configuration/seed: identity, correct speaker
  attribution, private knowledge, a listener missing two turns, a partial
  sentence-level presentation receipt, and an unspoken nonce suffix.
- Natural 12-turn conversations, with baseline and explicit game-state receipts/
  anti-repetition/silence-permission variants. The refined variant receives a
  scripted authoritative inspection-complete event at turn seven; that is an
  offline game-state fixture, not an LLM-executed action.
- Three public-only director probes: addressed next speaker, urgent NPC warning,
  and player taking the floor. JSON grammar constrains syntax/IDs, not semantic
  policy correctness. Recorded game-policy overrides illustrate why eligibility,
  safety, and player priority remain game-owned.
- A separate 12-turn lane through the actual reusable backend's generated
  character context, isolated sessions, prepared presentation receipts, and
  listener observations. Its timing includes different instructions/guards and
  is not a controlled latency comparison against the compact layouts.

## Measurement and interpretation

The compact layouts use the same native decode/sampler harness, single active
sequence, longest-identical-prefix reuse, and safe full-reset fallback if the
runtime cannot remove a suffix. JSON records prompt/reused/generated tokens,
prefill and generation time, first-token latency, and cache-reset/output-limit
flags. This demonstrates sequential reuse of one common prefix; it does not
implement persistent multi-sequence shared KV branches or live lookahead.

Exclude each configuration's first turn when comparing warmed prefill latency.
The model is warmed before the matrix, but kernel/shape warmup and the fixed
configuration order can still affect timings. Independently generated rollouts
diverge, so later inputs are not perfectly paired. Two seeds and this small
scene establish a lead worth investigating, not statistical generality or
end-to-end game performance. No TTS, microphone, facial animation, tool
execution, frame contention, or audible overlapping interruption is measured.

Quality findings are warnings, while invalid setup/inference/history operations
fail the test. A green Automation exit means the experiment ran; it does not
mean every model response passed quality review. Exact marker checks cannot
detect all semantic leaks, paraphrased hallucinations, subtle role drift, or
repetition. Inspect raw responses and delivered prefixes as well as scores.

The interrupted fixture confirms only a complete sentence and strips the
unspoken nonce from listener input. It is not word-aligned audio accounting.
Native replies may have leading whitespace; the fixture finds the first
meaningful sentence while preserving the original prefix index for the receipt.

## Invalid preliminary runs

Keep these local artifacts for debugging, but exclude them from conclusions:

- Harness v1 (`20261012-015618.json`, UTC filename): an unsupported low-level
  chat template produced an empty formatted prompt, leaving BOS-only inference.
- Harness v3 (`20261012-020343.json`): compact/natural lanes completed, but the
  actual-runtime interruption fixture incorrectly treated leading whitespace
  as a delivered sentence and attempted an empty listener observation. Its
  overall `report_valid` flag is false and the native lane is incomplete.

Harness v2's compact results are exploratory; use the final v4 report for the
complete combined experiment. Empty formatted prompts now fail immediately,
and every final report includes a validity flag and harness version.
