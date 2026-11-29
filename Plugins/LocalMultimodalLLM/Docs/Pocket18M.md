# Pocket 18.2M: v0.5 development default

The stable provider remains **pocket-tts**. New settings and the showcase Starter
preset use `Models/PocketTTS/english_18m_refl_2026-10`. No Blueprint graph changes,
extra component, Python environment, server, or account login are required.
Published v0.3 downloads have not changed.

Required local model files:

- `model.safetensors`: Kyutai `english_18m_refl_2026-10` full cloning checkpoint;
- `tokenizer.model`: its matching tokenizer.

The native adapter embeds the pinned Pocket v4.0.1 Rust implementation using
INT8 Q80F32 CPU inference. It loads weights only from existing local files;
network/token/download implementations are not linked into this adapter.
Model weights remain outside Git and are allow-listed into assembled Starter
downloads. They are not the old sherpa ONNX files and are not interchangeable.

## Compatibility

All four CC0 IDs remain unchanged: `pocket-caro-davy`, `pocket-bill-boerst`,
`pocket-peter-yearsley`, `pocket-stuart-bell`. Custom consented references and
the existing `Voices` catalog continue to work. Character/session routing,
spatial playback, loudness leveling, interruption and MetaHuman PCM events
remain provider-neutral.

An existing **explicit** ModelPath to the January sherpa ONNX folder retains
the old adapter. Reset that setting or enter the new path to switch. The bridge
has the same default, but existing serialized overrides are intentionally
preserved. Startup logs `Loaded shared Pocket 18.2M REFL INT8 CPU runtime` when
the new model is actually selected. An incomplete new install fails with an
actionable error; it does not silently speak through a different model.

The existing local Ada/Taro showcase and Blueprint component templates were
audited in Unreal after this update: no January Pocket override remained.
Taro's saved bridge inherits the new path; Ada's character component uses the
updated project TTS settings. The older showcase setup helper now selects the
Starter preset and CC0 voices, and primary duration/lore qualification tests
target 18.2M. Only the deliberately legacy smoke test targets the January model.
The migrated duration qualification passed all 32 short voice/seed cases, a
10.40-second slower-delivery case within the 12-second cap, forced guard failure,
and recovery. Native lore-bias qualification also passed with 18.2M speech.

One model is shared across compatible components; requests serialize and up to
16 conditioned voice references are cached. Prewarm conditions the voice without
publishing speech. Default worker count is two. The process-wide native CPU
pool keeps the first loaded thread count; incompatible later counts fail
explicitly. The small DLL/pool remains loaded until process exit, while the
model weights and voice cache are freed with the last owning component.

Keep `OutputSampleRate=0` and `SpeakingRate=1` for streaming 24kHz mono output.
Explicit rate/speed overrides use completed-buffer resampling, with speed
changes also affecting pitch. REFL's drifting head uses one sampling step;
the old QualitySteps setting does not tune it. The model's recommended
temperature is used. Seed is applied independently per request.

Audio duration, cancellation and native errors never mark an incomplete segment
as complete. The adapter retains one PCM chunk for the final fade. Streamed and
final PCM match exactly, so playback, face animation and delivery receipts use
one timeline. The upstream text-length duration heuristic is replaced by the
host's explicit bounded audio budget, and the latent producer queue is bounded.

## Automatic leading-quiet gate (v0.5 development)

Native 18.2M now detects the onset of generated speech before publishing initial
PCM. It requires 30 ms of sustained onset (rather than a codec-startup impulse),
removes only a clearly quiet prefix, retains 40 ms of pre-roll, and then
passes every later sample unchanged. This is not a fixed 100 ms cut or microphone
VAD. The detector uses short 5 ms windows with conservative -75 dBFS RMS / -60
dBFS peak thresholds. A short all-quiet clip, or one second without a detected
onset, retains the original prefix unchanged rather than discarding soft speech.
The bounded scratch is roughly one second of mono float PCM, with no model call,
sleep, extra thread, or user setup field.

The gate runs inside the native adapter before stream/final assembly, loudness
normalization, playback and MetaHuman publication. Both PCM forms therefore keep
the same shortened timeline for face animation and delivery receipts. Raw native
generation-duration limits still apply before trimming, and cancellation while
buffering cannot publish a completed utterance. Explicit resampling uses the
already-gated source. The legacy January ONNX adapter is unchanged.

Trailing silence and internal pauses are intentionally retained. A trailing gate
would require its own short look-behind buffer and handoff/quiet-phoneme tests;
it must not remove the router's intentional inter-segment/cue pauses or infer that
an unfinished utterance was delivered. There is no trailing-trim claim here.

Removing quiet samples saves their playback time, not necessarily their whole
duration from first-PCM timing: synthesis must still reach a safe onset. See the
saved pipeline probes for renderer-start versus waveform-onset measurements.

### Onset qualification, October 31

- Editor and Win64 Shipping compiled/linked with the gate.
- Five focused automation checks passed: onset/chunk-boundary unit cases,
  native 18.2M parity/cancellation, duration failure/recovery, twelve four-voice
  `Soft`/`Fine`/`Here` ASR spot-checks, and recorded-input live pipeline playback.
- The first prototype opened on codec startup noise; the sustained-onset
  correction passed the additional transient and real-audio reduction checks.
- The final four pipeline utterances had approximately 50 ms of leading quiet
  at the report's -50 dBFS waveform-energy threshold. Native speech fixtures
  were 0..110 ms; all twelve initial words were recognized without hotword hints.
  This is not subjective listening or proof of arbitrary quiet-phoneme safety.
- Gate-only synthetic processing averaged 0.0233 ms per utterance over 1,000
  iterations. This is not total TTS, game-frame overhead, or a hardware guarantee.
- With the same stored questions, the final small Gemma run estimated first
  speech at 0.85 s focused / 0.98 s directed-group. Generated replies and cache
  states differ from earlier runs, so these are observations, not a controlled
  end-to-end speedup ratio. Device latency and MetaHuman/rendered PIE are excluded.

Evidence: `Saved/Logs/pocket-onset-checks.log`,
`Saved/Benchmarks/PocketOnsetSpeech`, and UTC-named pipeline run
`gemma-4-e2b-it-qat-20261101-020356`. The prior prototype remains in its separate
pipeline report. No trailing-trim, release upload, or interactive lip-sync
acceptance is implied.

## Validation on 2026-10-23

- The native DLL compiled without an external server dependency.
- Direct ABI smoke: four voices, mid-stream cancellation, one-second duration
  failure, and successful recovery all passed.
- Unreal Editor automation: `LocalMultimodalLLM.Native.Pocket18M` passed,
  including voice switching, shared-owner lifetime, stream/final PCM equality,
  de-clicking, cancellation and 16kHz output override.
- Legacy `LocalMultimodalLLM.Native.PocketTtsSmoke` also passed.
- Final native/speech regression selection: 10/10 passed (including Parakeet,
  voice routing, mock procedural playback, and speaker embedding).
- Editor and Shipping targets compiled. The Shipping receipt includes the new
  native DLL, both approved model files and direct-distribution notices.
- A clean Full source/runtime stage passed distribution validation. Its 526
  copied files were byte-verified and the one disposable stage was removed;
  no extra extracted release/model copies were retained.
- In that headless Unreal probe, warmed first PCM callbacks were approximately
  51–71ms across the four short voice probes. This is not first audible sound,
  a clean timing qualification, or the earlier executable's 22ms median.

Interactive group conversation, interruption/lip-sync acceptance and a clean
packaged-game launch remain release gates. Do not advertise these checks as
completed merely because a native/component test passes.

## Maintainer build

`Scripts/BuildPocketRuntime.py --upstream <extracted-pocket-v4.0.1> --install`
prepares one incremental workspace at `Saved/Native/PocketTts-v4.0.1` and builds
the DLL with Rust/MSVC/CMake. It never clones model weights. Cargo.lock pins the
dependency closure, VERSION.json records artifact/source hashes, and dependency
notices are retained. A changed existing DLL is not overwritten automatically.
`--licenses-only --install` refreshes the inventory without replacing the
already installed artifact. Use the storage preflight before rebuilding.

The native upstream code is MIT; the small integration wrapper is Apache 2.0.
Weights are CC BY 4.0 and retain Kyutai's consent/prohibited-use conditions.
Static dependencies have their separate recorded terms. Update the Fab
third-party declaration and review those terms before releasing a new archive.
