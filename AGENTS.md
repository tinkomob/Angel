# Angel development guide

Angel is a Windows x64 Max for Live singing instrument for Ableton Live 12 and Max 9. Keep the device compact and horizontal so the complete interface fits the Live device slot.

## Project map

- `source/device.py` generates the editable Max patcher in the repository root as `Angel.amxd`.
- `source/instrument.json` is the generator input and stores the Max parameter definitions and persistent device identity.
- `source/angel.cpp` connects Max and Live events, the background Modern renderer, UI updates, and the audio callback.
- `source/voice.hpp` implements playback, MIDI timing, voice allocation, expression, and MPE.
- `source/modern.hpp` manages the separate Modern worker and its render results.
- `source/modern.py` is the offline DiffSinger renderer used for inference, voice layers, and caching.
- `angel6.js`, `angel-lyrics.js`, and `angel-xy.js` implement Live API and device interface behavior.
- `source/install-modern.py` and `source/setup.ps1` install the optional Modern runtime and voicebanks on Windows.
- `source/package.py` embeds the native external, JavaScript dependencies, and third-party notices into the distributable device and ZIP.
- `source/check.cpp`, `source/test-bridge.cjs`, `source/test-lyrics.cjs`, `source/test-xy.cjs`, and `source/test-advanced.cjs` exercise native behavior and simulated Max interactions.
- `.github/workflows/release.yml` builds on each push and publishes verified assets.

## Build and verification

Use Windows x64. Native builds need Visual Studio C++ Build Tools, CMake 3.20+, Git, PowerShell, Python 3, and Node.js. From the repository root:

```powershell
./source/dependencies.ps1
./source/build.ps1
node source/test-bridge.cjs
node source/test-lyrics.cjs
python source/device.py
node source/test-xy.cjs
node source/test-advanced.cjs
python source/package.py
git diff --check
```

Dependencies are fetched at pinned commits into the system temporary directory. The native build and checks also use a temporary build directory. Do not add build caches to this project. In particular, if writing Go, keep Go build and test caches outside the repository.

The local optional DiffSinger integration check is `& "$env:TEMP/angel-build/Release/check.exe" --modern`. It needs the local Modern runtime and the separately downloaded voicebanks. GitHub Actions intentionally does not download licensed voicebanks. Native and simulated interface checks do not replace opening the device and trying it in Live.

## Max and audio changes

- Preserve the device's compact, horizontal presentation and make new controls fit Ableton's device slot.
- Treat parameter identifiers, order, type, range, and defaults as part of saved Live Set compatibility. Update them deliberately in `source/instrument.json` and the generator. Avoid renumbering or reusing identifiers. Existing Live Sets may retain old parameter types.
- Keep presentation, control routing, embedded dependency declarations, and generated `Angel.amxd` in sync. The generated collective bundles `angelvoice25~.mxe64`, `angel6.js`, `angel-lyrics.js`, and `angel-xy.js`.
- Keep real-time audio processing bounded and allocation-free. Do file access, model inference, and expensive preparation on the background worker. Transfer completed results safely to the audio thread.
- Preserve MIDI clock, tempo, note duration, clip boundaries, transport restart, reset behavior, and arrangement or Session clip tracking when changing playback scheduling.
- MPE uses MIDI channels and running status. Keep per-channel pitch bend, slide (CC74), pressure, note ownership, and note-off independent in Poly. Verify Mono and Poly after changes to MIDI parsing or expression.
- Keep the Default engine independent from the Python Modern setup. Modern must keep working offline once its runtime, packages, and models are installed. Do not commit downloaded voicebanks, private user data, local caches, or credentials.
- Keep voicebank download URLs and SHA-256 checks aligned with the upstream archives. Preserve upstream license notices and point users to the current voicebank terms before they install or use models.
- Regenerate the patch and package after changing embedded code or the native external. Do not hand-edit a built `.amxd` as the source of truth.

## Release process

Every push runs `.github/workflows/release.yml`. A successful push to `main` publishes a Windows x64 release containing `Angel.amxd`, `Angel-Windows-x64.zip`, and `SHA256SUMS.txt`. Other refs publish prereleases. The ZIP includes the editable device dependencies, third-party notices, README, and the one-click Modern installer. Check the workflow and release assets after a release-relevant push.

## Scope and compatibility

The supported deliverable is Windows x64 for Ableton Live 12 with Max 9. Keep Modern's Python runtime private to Angel and verify the supported Python, ONNX Runtime, NumPy, CUDA, and voicebank versions before changing pins. Document user-visible setup or compatibility changes in README.md and in automated release notes.
