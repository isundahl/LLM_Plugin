# Fab review response: v0.1.0 beta replacement

This checklist addresses the issues reported across the Fab technical reviews.

## Latest review corrections

1. Completed the Fab Technical Information block with all three code modules
   and their module types, Blueprint/C++ counts, replication status, supported
   platforms, dependency notes, and the public documentation URL.
2. Removed every maintainer PowerShell script from the marketplace archive.
3. Removed the optional NeuTTS and Chatterbox Python-sidecar provider source
   from the Fab profile. Native Pocket TTS remains included and functional.
4. Changed the `.uplugin` `EngineVersion` to Fab's required base value `5.8`;
   the release remains validated with Unreal Engine 5.8.1.
5. Added Fab validation that rejects scripts, executables, and source that
   attempts to launch `python.exe` before an archive can be produced.

## Corrected submission archive

- File: `LocalMultimodalLLM-0.1.0-beta-UE5.8.1-r9-Fab-Starter-Core-Win64.zip`
- Size: approximately 3.32 GiB
- SHA-256: `ab774640640f2c56c68ef127c63f3ab8ab832f480b8a117da65bc06f54da4445`
- Layout: one top-level `LocalMultimodalLLM/` plug-in folder
- Target: Unreal Engine 5.8 Win64; validated with Unreal Engine 5.8.1

## Corrections made

1. Added Fab's required base `EngineVersion: 5.8` and explicit Win64 platform allow-listing to
   the plug-in descriptor.
2. Added the publisher and year notice to the first line of every distributed
   code file. Upstream third-party copyright and license notices remain intact.
3. Moved shipped native third-party runtimes into clearly marked
   `Source/ThirdParty/<Library>/Bin/Win64` directories and updated staging and
   runtime loading paths.
4. Removed generated `Binaries`, `Build`, `Intermediate`, and `Saved`
   directories, PDBs, maintainer test sources, and other development artifacts
   from the customer archive.
5. Added automated checks for descriptor metadata, code notices, forbidden
   directories, third-party placement, and Fab's path-length ceiling.
6. Explicitly disclosed the required built-in Unreal Engine **Audio Capture**
   plug-in in the descriptor and product-page copy.
7. Expanded the Technical Information and third-party declaration worksheet in
   `Docs/FabListing.md`.
8. Consolidated all plug-in assets beneath the single required
   `Content/LocalMultimodalLLM` pack folder.
9. Added a dedicated Fab packaging profile that omits external EULA, license,
   notice, privacy/policy, and conduct files from the marketplace archive. The
   third-party software declaration remains the marketplace record for bundled
   dependencies; the public source and non-Fab distributions retain their
   applicable upstream notices.

## Verification completed

- Clean distribution validation: passed for Core and Full profiles.
- Fab Starter Core validation: passed.
- Unreal BuildPlugin: passed for Win64 Unreal Editor Development, Unreal Game
  Development, and Unreal Game Shipping.
- Packaged forbidden directories: 0.
- Longest ZIP entry path: 104 characters.

## Publisher portal actions before resubmission

1. Replace the existing Project File Link with a direct, no-login URL for the
   newest corrected ZIP and verify it in a signed-out browser.
2. Paste the revised Description and Technical Information from
   `Docs/FabListing.md`. Ensure **Audio Capture** remains named as a required
   built-in dependency.
3. Use these Tools and Plugins fields: Tool type **Code Plugin**; C++ classes
   **11**; Blueprints **0**. The plug-in exposes Blueprint-callable C++
   components and nodes but does not ship Blueprint asset files.
4. Select **This product uses third party software** and keep the submitted Fab
   Third Party Software Declaration associated with the listing.
5. In the reviewer note, state that the replacement archive removes generated
   artifacts, relocates third-party runtimes under `Source/ThirdParty`, adds
   required metadata, consolidates content under one named pack folder, removes
   external licensing/policy files from the Fab artifact, and passed
   Development and Shipping builds.
