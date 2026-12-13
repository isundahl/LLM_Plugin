# One-reply lookahead simulation

Historical offline experiment. The later [native live integration](LiveLookahead.md)
implements the matching-parent/discard/one-slot path. Boundaries and results below
describe the simulation as it ran, not the current opt-in router or real audio.

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Maintainer-only v0.5 prototype. The live router still waits for delivered-history
acknowledgement before generating the next turn. This test does not change that
behavior, Blueprint setup, model weights, TTS providers, or demo assets.

## Revised scope

- One loaded model, three separate private character profiles and heard views.
- One provisional future reply, not a whole-scene script or a multi-turn chain.
- Generate from committed heard history plus an ephemeral expected-parent line.
- Never add an unplayed overlay or candidate to committed conversation history.
- Promote once only after matching complete parent delivery and fresh context,
  history, hearing, eligibility, conversation and player-floor checks.
- Invalidate on interruption/state changes; regenerate from delivered speech.
- Keep director/whole-scene interruption choreography as an optional v1 research
  candidate. It is not required for v0.5 and has no release commitment.

## Reproduce

Build the Editor target, close the editor, and run:

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' `
  '.\LLM_Plugin.uproject' -unattended -NullRHI -nosplash -NoSound `
  -DDC-ForceMemoryCache -LocalLLMRunLookahead `
  '-ExecCmds=Automation RunTests LocalMultimodalLLM;Quit' `
  '-TestExit=Automation Test Queue Empty'
```

Without `-LocalLLMRunLookahead`, the model experiment explicitly skips inference.
`GroupConversation.LookaheadDependencyPrototype` needs no model and tests
one-slot capacity, stale callbacks, duplicate promotion, invalidation, and text
bounds. Test sources are excluded from customer release staging and Shipping.
Reports go under `Saved/Benchmarks/OneReplyLookahead`, never into release/Git.

## What is measured and simulated

The model calls are real Starter Gemma 4 E2B QAT inference with the pinned
native runtime, 8192-token context, and a 128-generated-token bound. The compact
shared-first fixture uses the current low-level template/plain-text fallback,
not the full production character-prompt builder. Seeds 42 and 73 each run
12 controlled question-driven contributions in sequential and one-reply-ahead
modes (48 contributions), plus natural discussions capped at 12 turns each.
An empty controlled answer is a test failure. An empty natural contribution is
recorded explicitly and ends that exchange without queuing speech or committing
an empty history entry. This is fail-closed yield behavior, not proof the model
intentionally judged that it had nothing useful to say. An exact repeated own
line also ends the natural prototype exchange before playback. This does not
detect paraphrased repetition or qualify a smarter next-speaker policy. No filler is generated
to force a natural exchange to reach twelve turns.
Fixed speaker order isolates dependency mechanics; no automatic next-speaker
ranking or director decisions are being qualified.

The lookahead lane generates the candidate before appending the parent receipt
to the simulated committed transcript. It keeps that candidate out of history
until promoted and presented. Actual model timings are compared against a fixed
**synthetic 3000 ms parent playback window**. This tests scheduling arithmetic,
not real concurrent inference/audio. Reported synthetic boundary waits exclude
TTS synthesis, PCM queues, facial solving, initial startup and gameplay contention.
They are not measured audible gaps or a zero-latency claim. Shorter parent lines
or slower hardware can still underrun.

Sixteen invalidation probes (eight cases, two seeds) prepare actual candidate
text before testing player interruption mid-parent, changed world context,
missing hearing/eligibility, unexpected history mutation, provider failure,
stale conversation, interruption before playback, and a silent PTT hold. Only
the silent-hold case may promote. Interrupted cases regenerate after the player
finishes, from the delivered prefix and actual player transcript. The unspoken
`ABANDONED_SPEECH_671` marker must not appear in that regenerated response,
including when the old draft's token sequence was recently evaluated.
Regeneration uses the actual new player question as current input, not a
coordinator instruction with the player question duplicated in history. A
nonempty answer is required; absence of the full marker and its numeric suffix
are checked separately.

Partial delivery is an explicitly supplied text receipt, **not** guessed from
elapsed audio duration. The prototype uses one complete text receipt per parent;
production audio must validate the actual set of mapped segment receipts.
The slot's dependency metadata is supplied by game code, not generated by the LLM.

## Full-runtime recovery lane

Harness v4 also runs four player-recovery cases through the actual backend,
production character/world formatter, and native presentation ledger. The
expected parent is transient scene-direction input, not a heard observation.
Its prepared child reply is cancelled before presentation, discarded KV state
is invalidated by the native receipt path, and only the actual parent prefix
(if any) becomes an NPC observation. The real new player question then uses
the player-response path. Nonempty recovery and absence of the unspoken full
label/numeric fragment are strict checks. This lane does not qualify normal
native lookahead promotion or real audio cancellation.

The compact fixture's empty recovery is still recorded as a quality finding,
not reclassified as a successful reply. Full-runtime and compact results are
reported separately rather than silently changing every prompt format.

## Acceptance before live integration

Review raw lines for role/knowledge drift, unsupported action claims, and loops;
the exact-marker scorer is not semantic qualification. Then implement a native
ephemeral-history overlay, connect one-slot ownership to the router, and add
foreground priority/preemption. Revalidate before playback, reject late events,
and safely invalidate discarded KV suffixes. Qualify those changes with the full
production formatter and existing history/cancellation tests. Silent bounded
TTS preparation, PCM/face cancellation, real audible gaps, and CPU/Vulkan/CUDA
live-scene acceptance remain separate gates. Do not enable more than one future
draft until these invariants and memory budgets are verified.

The current native backend rejects observations while a prepared reply is
pending. Normal lookahead therefore needs a narrow, validated **matching-parent
confirmation** operation before promotion; merely removing that pending-history
guard would permit arbitrary stale snapshot mutation. Confirm the exact parent
receipts, update heard history without adding candidate text, and retain the
candidate only while its dependency still matches. Unpresented scene candidates
also need an explicit discard lifecycle that does not clutter spoken history
with interruption markers. The existing cancellation test path retains an
interruption metadata marker even when no words played. These native integration
gates are not implemented by the simulation.

The initial harness-v1 run (`Saved/Benchmarks/OneReplyLookahead/20261012-050534.json`)
failed after three natural contributions because the next model result was
empty. It is retained as an invalid artifact, not a qualified comparison.
Harness v2 separates controlled mechanics regression from variable-length
natural dialogue and explicitly tests that empty candidates never become
playback-ready. The natural-language quality gate remains separate.

Harness v2 (`Saved/Benchmarks/OneReplyLookahead/20261012-051122.json`) passed
dependency mechanics but raw review found exact loops and two empty regenerated
responses; its old no-leak check was therefore weak in those cases. Do not treat
that mechanics pass as successful player-response recovery. Harness v3 adds a
conservative exact-repeat stop and strict nonempty regeneration using the
player-question input shape. These are prototype changes, not live-router fixes.

## Results: 2026-10-12

Final harness-v4 report:
`Saved/Benchmarks/OneReplyLookahead/20261012-052526.json`.
Log: `Saved/Logs/V05-OneReplyLookahead-V4-Automation.log`.
`mechanics_valid=true`, `language_quality_qualified=false`. Earlier v3 report
`20261012-051659.json` failed its nonempty compact-recovery check and is retained
as an invalid artifact; no failing assertion was weakened into a successful
player reply. Compact failures and actual-backend recovery are distinct lanes.

- 48 controlled contributions across two seeds and two scheduling modes.
- 16 model-backed boundary probes: only the two silent-PTT cases promoted;
  all 14 invalidated candidates were rejected.
- Four actual-backend recovery cases all produced nonempty in-character
  uncertainty about departure, without the unspoken label or its numeric suffix.
  Their provisional parent input and candidate text never entered committed
  history. The current native cancellation metadata marker remains, as noted
  above; it is not a committed candidate utterance.
- Natural discussions stopped after three contributions for seed 42 (empty
  output), and six for seed 73 (exact repeated own line rejected). Both schedules
  stopped at the same boundary. Repetition was stopped, not semantically solved.
- All measured lookahead generation fit the hypothetical 3000 ms parent window
  on this CUDA0 machine. Synthetic LLM-only handoff wait was zero; actual TTS,
  audible gaps, gameplay contention, and full-runtime normal-promotion timing
  were not measured. No real-time/zero-latency release claim follows.

Manual quality review still found unsupported dispatch-notation language in the
natural fixture. All four native canary drafts also copied parent/speaker labels
into a multi-speaker-looking script; they were deliberately cancelled and never
presented. Add single-speaker draft validation/retry before live promotion, and
qualify grounded character generation separately. The simulator is not a
release-ready autonomous conversation system.

Editor and Shipping builds passed. The final regression run has 37 successful
statuses: 36 executed checks (including the model simulation) and one explicitly
skipped legacy opt-in experiment. Clean Full distribution validation also passes.
This work changed documentation and maintainer-only prototype tests, not the
live router, demo assets, models, Git publication, or release archives.

Next: implement native matching-parent confirmation and unpresented-draft
discard, add speaker-output validation, then connect one-slot ownership and
foreground cancellation to the live router. Silent PCM/TTS preparation comes
after those text/history gates. Director choreography stays a possible v1 mode.
