# v0.5 speech defaults and duration regression

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Local development changes, not a published Starter update.

## One automatic vocabulary control

**Automatic Lore Speech Biasing** defaults on and controls both collection and
native Parakeet hints. The older `bUseVocabularyHints` field is retained for
serialization/direct adapter compatibility, but hidden from the editor. The
project's effective configuration overrides its stale experimental value.

Automatic collection uses exact registered names/proper-name spans, never an
LLM or generated soundalikes. It no longer collects every long lowercase word
or isolated sentence-initial verb. It retains at most 64 session candidates and
submits at most 32 automatic terms. Authored entries come first; the combined
cap is 128 terms/aliases and 4,096 characters. Missing matching tokenizer warns
and continues ordinary greedy transcription. Privacy scopes, activation tags,
authored correction priorities and runtime invalidation remain intact.

This is deliberately conservative. Lowercase jargon and missed rare terms can
still be supplied through the authored vocabulary. Biasing changes decoder
probabilities; it does not guarantee an exact transcript.

The native synthetic check initially found a beam-decoder hallucination on
digital silence. Exact/near-zero digital input (peak at most 1e-7) now returns
empty without invoking the decoder. This is not a room-noise threshold, VAD
replacement or proof of robustness on noisy microphones. The worker does not
submit an empty transcript to dialogue.

## Pocket duration and PCM fixes

The queue splitter previously balanced character lengths across sentence
boundaries. For the failing bridge line, it could send a completed sentence
plus the unfinished prefix of the next. Complete sentences now split first;
long individual sentences still use the existing clause splitting. Pocket adds
terminal punctuation only to its synthesis copy. Subtitles and receipt offsets
retain the original text.

Native callbacks and the final waveform also disagreed: the pinned sherpa
[Pocket implementation](https://github.com/k2-fsa/sherpa-onnx/blob/v1.13.2/sherpa-onnx/csrc/offline-tts-pocket-impl.h)
applies silence scaling to the final waveform after callbacks. Our old 0.2
setting shortened only that final buffer. It is now 1.0, preserving the same
timeline for playback, facial PCM, completion buffers and receipt clocks.

The eight-second audio ceiling was not raised or disabled. Native Pocket checks
it even for direct calls with no callback, and the component validates batch-only
final buffers before publication. Duration stops remain errors, not silently
accepted complete speech. The independent wall-clock watchdog remains enabled.

## Checks and limitations

- Editor Development and Shipping builds passed.
- Four focused vocabulary/TTS tests passed, including privacy, bounds, the
  combined switch, sentence preservation and initials/title handling.
- Native Pocket: the bridge regression completed for all four bundled voices
  at seeds 42 and 7 (16 utterances, 1.60–3.44 seconds), with equal callback/final
  PCM sample counts. A deliberately one-second budget stopped generation;
  subsequent synthesis recovered. This does not prove arbitrary stochastic
  Pocket prose can never drift.
- Native Parakeet: English/German/Spanish/French fixtures passed with actual
  submitted hotwords. Synthetic rare-name and ordinary-speech controls passed
  biased/unbiased; digital silence remained empty after the fix. The initially
  observed spelling gain was not reproduced as a gain on the final TTS waveform,
  so no WER improvement or benchmark speed claim is made.
- Older-pack fallback: the same four language fixtures transcribed with hints
  requested but `bpe.vocab` absent, reporting zero applied hints and a clear
  fallback warning. The fixture used temporary hard links, not model copies;
  those links were removed after success without changing canonical files.
- Live worker/Pocket/audio-renderer group test passed using production 96-character
  segments, seed 42 and up to two-sentence replies, rather than the earlier
  restricted 48-character/one-sentence fixture. Three rehearsed turns released;
  the group reached its turn limit, player interruption invalidated future work,
  foreground speech recovered and background maintenance completed.
- Full distribution validation passed in one byte-verified disposable stage.

The live test injects synthetic player activity/transcripts into a transient
world. It does not exercise a physical microphone, MetaHuman, authored level,
subjective listening or a clean customer packaged build. Those remain acceptance
gates. No model weights or native dependency DLLs were replaced for this pass.

Small evidence lives under `Saved/Logs/speech-defaults-*` and
`Saved/Benchmarks/LoreSpeechQualification.txt`; the earlier failure logs are
preserved separately. No release archive, commit, push or upload was made.
