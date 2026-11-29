# Gemma 4 E2B assistant / MTP (v0.5 development)

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

This branch implements an embedded **draft-mtp** decoder. It does not launch
llama-server or pass server command-line flags to a DLL. Upstream CLI equivalents
are `--spec-draft-model <assistant.gguf> --spec-type draft-mtp
--spec-draft-n-max 3`, not `--assistant`. See the
[upstream server documentation](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md).

## Discovery and behavior

When loading architecture `gemma4`, the runtime uses `files.draftModel` if
supplied, otherwise looks beside the target GGUF for
`mtp-gemma-4-E2B-it.gguf`. The local tested target is Gemma 4 E2B IT QAT
`UD-Q4_K_XL`; do not rename an unrelated assistant to this filename.
The sidecar is loaded once, shares the target KV cache, and is released before
the target context. Width, NextN availability and KV tail-removal support are
checked before enabling. A missing or incompatible assistant keeps normal
target decoding available. No automatic download or new model copy is made.

Normal text dialogue and the development background director probe use up to
three assistant drafts per verification batch. The ordinary target sampler
remains authoritative, including grammar and RNG. Rejected drafts never become
speech, history or canon. Early stopping/cancellation removes the unaccepted KV
suffix before normal context retention. The one-token decision scoring path is
unchanged; short memory classifiers can disable drafting to avoid overhead.
Media and legacy evaluator paths are not claimed to be accelerated.

The load log explicitly reports `Gemma MTP assistant enabled` and the model-load
status includes `speculative=draft-mtp`. `-LocalLLMDisableMtp` is a diagnostic
opt-out. This is separate from reasoning mode: thinking may remain **disabled**
while MTP is enabled. Drafting is not hidden chain-of-thought.

On this development branch, both target and assistant automatically use
[persistent native CPU pools](NativeThreadpools.md), with sleeping idle workers,
below-normal CPU priority and ordered teardown. There is no extra Blueprint
setup. The old target-only diagnostic timing is not a final MTP speed guarantee.

## Validation and limits

The implementation uses the matching llama.cpp **51ce9c11a6f2** extension ABI.
Do not mix headers/import libraries/runtime DLLs from different revisions.
The paired development audit records constrained and unconstrained outputs,
draft acceptance, timing and an independent same-prefix single-token target
oracle behind `-LocalLLMDirectorReferenceAudit`. That cross-context comparison
was inconclusive: its non-MTP control also differed, even with cloned prompt KV
and matched graph settings. It is retained as a diagnostic, **not** a passed
equivalence test. The normal audit separately verifies every selected MTP token
against full-vocabulary grammar masking of the actual target logits. Whole-run
greedy text is not claimed bit-identical to non-MTP decoding. Timing is
workload-specific; drafting does not improve prompt
prefill and is not guaranteed to speed up tiny grammar decisions.

The local sidecar is approximately 56.5 MiB on disk, with additional runtime
buffers. No VRAM or latency guarantee is inferred from file size. Published
Starter archives, download links and release manifests have **not** been rebuilt
or uploaded by this change. Including the assistant in a future release requires
its own license/packaging and clean-machine validation.
