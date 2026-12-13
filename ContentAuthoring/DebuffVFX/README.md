# Optional locally licensed debuff VFX assets

Six optional Cascade ParticleSystem candidates from the Infinity Blade: Effects,
Paragon: Grux and Paragon: Crunch Fab/Marketplace packs. Each source package and
its transitive project dependencies are listed in Manifest.json.

Restore the listed files from your own licensed Epic Games Launcher VaultCache
(pack directory / data / Content / ...) to the repository-relative paths in Manifest.json.
Place the three pack folders under Content/Effects/Packs and preserve their internal layout.
Keep the project DefaultEngine.ini package redirects for the original Fab paths.
Verify SHA-256 against the manifest for this specific downloaded revision.
If a different source revision is present, verify the dependency closure in UE
before using it. Do not upload third-party raw assets to the public repository.

UE 5.8.4 loaded all 85 packages and six ParticleSystem targets in an isolated
project containing only this selected content; the required 12 engine packages
also loaded. These are imported resource candidates, not linked gameplay effects.
Niagara conversion is optional and was not performed; no gameplay behavior or
existing assets were changed. Visual preview and integration are separate work.
