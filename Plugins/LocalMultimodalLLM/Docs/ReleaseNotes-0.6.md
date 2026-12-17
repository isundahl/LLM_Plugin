# Local Multimodal LLM 0.6.0 Beta

- **Unreal Engine 5.8 and 5.9 (Win64).** Use the Starter Core and optional
  MetaHuman bridge built for the same engine minor version as your project.
  See [packaging](Packaging.md#engine-versions) for source builds.
- **Group conversations.** Automatic nearby conversations now allow seven
  turns instead of four. The model can stop earlier. Manually configured
  limits are unchanged. When the last delivered line ends in a question,
  a directed exchange budgeted for 2–11 turns can route one extra closing
  answer. The selected character is asked to keep it brief. The model can
  also stop or leave the question to the player. No new Blueprint wiring
  or settings are required. The hard limit is 12 turns per burst.
- **Optional MetaHuman bridge.** Runtime-spawned characters can bind the
  bridge to existing speech without replacing their voice or body animation.
  Existing demo defaults are unchanged.

Dialogue, speaker selection and whether an answer is useful remain
model-dependent. The extra decision is not a guarantee of a reply. Keep
gameplay actions under Unreal's control.
