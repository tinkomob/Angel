# Angel

[![Build and release Angel](https://github.com/tinkomob/Angel/actions/workflows/release.yml/badge.svg)](https://github.com/tinkomob/Angel/actions/workflows/release.yml) [![Download Angel](https://img.shields.io/github/v/release/tinkomob/Angel?label=download&color=46bfa6)](https://github.com/tinkomob/Angel/releases/latest)

A Max for Live instrument that sings English and Spanish lyrics from MIDI. Choose among 20 classic voices or two optional offline DiffSinger singers, play chords and follow the highlighted words as you play.

## Install Angel v18

**Windows x64 · Ableton Live 12 · Max for Live with Max 9**. No compiler or GitHub account is required. There is no macOS build.

| What you want | Download | What to open |
| --- | --- | --- |
| 20 classic voices, no setup | [Angel.amxd](https://github.com/tinkomob/Angel/releases/latest/download/Angel.amxd) | Drag the file onto a MIDI track |
| Classic + optional DiffSinger vocals | [Angel-Windows-x64.zip](https://github.com/tinkomob/Angel/releases/latest/download/Angel-Windows-x64.zip) | Extract all, then follow [Modern setup](#modern-vocals-on-windows-x64) |

Use the release files above. GitHub’s **Source code** archives contain the build sources. For easy access in Live, save the device or the extracted Angel folder in your User Library under `Presets/Instruments/Max Instrument`.

### First sound

1. Drag **Angel.amxd** onto a MIDI track. Leave **Type** on **Default** and select **Word**.
2. Enter *I love you forever* and press **Enter**.
3. Create a one-bar MIDI clip with four C3 quarter notes in 4/4. Press Play. Each note sings one word.

If the external fails to load, extract the **[Windows ZIP](https://github.com/tinkomob/Angel/releases/latest/download/Angel-Windows-x64.zip)**. Keep Angel.amxd, angelvoice18~.mxe64, angel6.js, angel-lyrics.js and angel-xy.js together. Use the ZIP for editing in Max.

## MPE

Draw Pitch Bend, Slide and Pressure in Live’s MPE editor. Angel applies changes during playback in both engines without rendering the phrase again. Slide (CC74) adjusts brightness and pressure increases level. Use Poly to bend individual notes in a chord. Angel uses the lower MPE zone with channel 1 as master (±2 semitones) and channels 2–16 for individual notes (±48 semitones). RPN 0 sets the range per channel.

## Modern vocals on Windows x64

When upgrading to v18, rerun the installer below to update the local renderer to `modern18.py`.

**Type** starts on **Default**, which runs without Python. **Modern** uses the original DiffSinger ONNX models and vocoders locally. Voicebanks are separate downloads and are not included in the device or repository.

1. Review the [TIGER terms](https://github.com/spicytigermeat/tiger_diffsinger#license) and [LIEE terms](https://github.com/julieraptor/DIFFSINGER-LIEE-Immortal-Idol#terms-of-use). TIGER requires permission for commercial use. LIEE has specific restrictions including AI-generated music.
2. Close Live. Download the [Windows ZIP](https://github.com/tinkomob/Angel/releases/latest/download/Angel-Windows-x64.zip), choose **Extract All** and open the **Angel** folder.
3. Double-click **Install Modern.cmd**. Setup starts immediately. It downloads [Python 3.14.5 x64](https://www.nuget.org/packages/python/3.14.5) from NuGet, checks its SHA-256 digest and unpacks a private copy under your Windows user profile. Your system Python and PATH stay unchanged. Setup checks for a compatible NVIDIA driver, tests CUDA inference and falls back to CPU if unavailable.
4. Wait for **Installed Angel Modern**. The first run downloads about 1.2 GB of voicebanks plus Python packages and optional CUDA libraries. Allow several GB of free space. Setup stores the runtime, voices, logs and a 512 MiB audio cache in `%LOCALAPPDATA%\Angel\Modern`.
5. Reopen Live and drag the extracted **Angel.amxd** onto a MIDI track. Select **Modern**, choose **TIGER (M)** or **LIEE (F)** and select Normal, Soft or Power. Enter lyrics and press **Enter**. Start playing when **Playable ...** appears. Wait for the complete render before exporting. In Mono with Word phrasing, wait for **Phrase ready** when **Singing...** appears. If setup is missing or fails, check the Max console and `render-error.log` in the installation folder. Switch to Default to use the classic engine.

**Troubleshooting and updates**

- Use an internet connection during setup. If the download fails, check access to NuGet, PyPI and GitHub, then run **Install Modern.cmd** again. The installed voices work offline.
- If **Modern unavailable** appears, rerun setup from the latest ZIP and check the Max console. If CUDA fails, check `cuda-error.log`, update the NVIDIA driver and rerun setup. Each run selects the processor automatically and resets the manual CPU override.
- For updates, keep a backup of your Live Set and the previous device. Extract the new release into a separate folder. Load the new device on a fresh track to check the version before replacing old instances. Setup reuses installed voicebanks.

Angel keeps one renderer per Modern device, releasing the singer after two idle minutes. The renderer uses CUDA when installed with enough free NVIDIA memory and can fall back to CPU. To force CPU, create an empty file named `cpu-only` in the installation folder before opening the device. CPU rendering can take tens of seconds.

Angel prepares the center pitch first, then adds four pitch layers without interrupting held notes. During preview, notes far from the center pitch may sound less natural. The cache stores whole phrases and individual pronunciations so that changing one word can reuse the rest. Angel plays them from memory, matching pitch and duration to MIDI, including chords and legato. Word layers can follow MIDI and tempo immediately. Editing the melody or tempo may regenerate the connected take. New lyrics, singer, language or expression may need a new render. The instrument stays silent until the first layer is ready. MIDI playback uses samples synthesized by DiffSinger with rule-based timing and pitch contours. English uses CMUdict with a spelling fallback. Spanish uses approximate phonetic rules. Limit lyrics to 128 syllables.

The upper layer uses 587 Hz for LIEE and 523 Hz for TIGER. The acoustic model stays within its earlier range while the vocoder supplies the upper pitch. Angel adjusts vowel harmonics and pitch pulses during loading and playback. Sung varies vibrato timing, pitch and level across syllables. Monotone keeps the pitch stable. The renderer still uses five layers and 12 diffusion steps.

For an optional local integration test after installation and build, run `& "$env:TEMP/angel-build/Release/check.exe" --modern` from a scratch directory. It renders both singers and writes two 48 kHz mono float previews. CI does not download licensed voicebanks.

In Modern with Mono and Word selected, Angel also renders a connected vocal take when a suitable MIDI clip is available. The singer receives the note pitches and vowel durations together. **Singing...** means the take is being prepared in the background. **Phrase ready** means the take is available for matching notes. When the score is available at startup, Angel prioritizes the connected take after the first playable layer and fills in the remaining pitch layers in the background. Subsequent plays use the local cache. When the arrangement contains multiple clips, start the desired clip once to select its melody.

The connected take uses the first non-overlapping run of up to 32 notes and 20 seconds, one note per word. Rests still follow incoming MIDI. Unmatched pitches or lengths, chords, and other phrasing modes retain word or syllable playback. The positive half of Modern Tone applies a gentler high-frequency boost.

In Modern, hold a vowel with repeated letters such as `aaa uuu eee ooo`. Each group is one syllable even in Syllable mode. In English, `eee` is the vowel in “see”. Hyphens split separate attacks. Sustained notes use overlapping pitch-aligned grains to follow the length of the MIDI gate.

## Controls

- Drag **Voice XY** while holding a note or chord. Left darkens the voice and right adds brightness. Up increases vibrato and down reduces it. Double-click to return to the original sound. The separate Tone and Vibrato fields below the pad support automation and MIDI mapping. Both axes run during playback without starting a new render.

- Glide, Volume and Pitch use continuous automation in Live. Pitch accepts fractional semitones. Glide keeps its 0–2000 ms range with a quadratic response for fine adjustment at short times. Menus and switches expose their named discrete values. Existing instances in saved sets may keep the old parameter types.
- The lyrics field highlights held words in mint. Same keeps a shared highlight until the last voice releases. Different can show multiple active words, including repeated words in different positions. In Legato the highlight stays on the sustained word. Typing temporarily suppresses the overlay until Enter applies the new phrase.
- Mono is the default. Turn Legato on to carry a single lyric through overlapping notes. Glide sets the pitch transition time. Touching notes and notes separated by a rest start a new lyric.
- Legato defaults to Off. Overlapping notes glide in pitch as the next lyric begins. Glide ranges from 0 to 2000 ms and starts at 80 ms. A transition is limited to the time available on the destination syllable.
- Poly plays simultaneous pitches independently. Same advances once per chord, Different assigns successive lyrics per pitch. With Reset on, matched notes in a clip are ranked from low to high. For live keyboard input, Same groups attacks within 12 ms and Different follows arrival order. Repeating the same MIDI pitch retriggers that voice.
- Clip followed by milliseconds shows a matched MIDI clip note. MIDI indicates no position/pitch match for the last attack. Clip durations are cached on the device track and refreshed on edits. MIDI from upstream tracks and live keyboard input may not have corresponding clip data.
- Word is the default. One MIDI note plays one complete word, preserving the transitions between syllables. Four C3 quarter notes at 88 BPM sing I / love / you / forever. Hyphens explicitly split words.
- Syllable advances one syllable per note. The same phrase takes six notes in this mode.
- Fit groups syllables over the notes of the clip when Reset is On. Equal word and note counts use whole words. Fit requires clip metadata and supports monophonic passages up to 128 notes. It falls back to syllable stepping when the clip map is unavailable.
- Use Pitch to transpose by up to 24 semitones either way. Volume controls output level. Very short notes and extreme transpositions may reduce intelligibility.
- Reset when clip ends defaults to On. Matched notes use their position within each clip pass, so a late clock update or a missed attack does not shift later words. Off continues across clip boundaries.
- Enter applies typed lyrics. The dice button replaces and applies the lyrics in the selected language. It works offline.
- The device follows the containing track. Session launch notices can arrive after the initial MIDI attack. MIDI routed from another track does not include that track's clip metadata.


## Build from source

Use Windows x64 with Visual Studio C++ build tools, CMake 3.20 or newer, Git, PowerShell, Python 3 and Node.js. From the repository root run

```powershell
./source/dependencies.ps1
./source/build.ps1
node source/test-bridge.cjs
node source/test-lyrics.cjs
python source/device.py
node source/test-xy.cjs
python source/package.py
```

The dependency script fetches pinned sources into the Windows temporary directory. The build runs the native tests. JavaScript tests simulate the Live API and drawing calls. The patch generator overwrites the editable Angel.amxd in the repository root. Edit source/device.py to change the panel. Close any host using the compiled external before rebuilding.

## Releases

Each push builds and tests the device on GitHub Actions. Successful main builds publish a release. Other branches and tags publish prereleases. The Actions tab also supports manual rebuilds. Each build provides a bundled Angel.amxd, an editable Windows ZIP and SHA256SUMS.txt. The automated checks verify the archive contents without running Ableton Live.

## Credits

Angel uses [TalkIt_OSS](https://github.com/glebasos/TalkIt_OSS) and follows the voice order of [OpenTalkIt](https://github.com/glebasos/OpenTalkIt). See [third-party notices](https://github.com/tinkomob/Angel/blob/main/NOTICE.md) for engine data and SDK credits.
