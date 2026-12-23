# Angel

[![Build and release Angel](https://github.com/tinkomob/Angel/actions/workflows/release.yml/badge.svg)](https://github.com/tinkomob/Angel/actions/workflows/release.yml) [![Download Angel](https://img.shields.io/github/v/release/tinkomob/Angel?label=download&color=46bfa6)](https://github.com/tinkomob/Angel/releases/latest)

A Max for Live instrument that sings English and Spanish lyrics from MIDI. Choose among 20 voices, play chords and follow the highlighted words as you play.

## Install

1. Download **[Angel.amxd](https://github.com/tinkomob/Angel/releases/latest/download/Angel.amxd)** on Windows x64. Use Ableton Live 12 with Max for Live and Max 9.
2. Drag the device onto a MIDI track. Enter lyrics and press **Enter**.
3. Try four C3 quarter notes with *I love you forever*. In Word mode each note plays one complete word.

If the external fails to load, extract the **[Windows ZIP](https://github.com/tinkomob/Angel/releases/latest/download/Angel-Windows-x64.zip)**. Keep Angel.amxd, angelvoice11~.mxe64, angel6.js and angel-lyrics.js together. Use the ZIP for editing in Max.

## Controls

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
- Reset when clip ends defaults to On. Matched notes use their position within each clip pass, so a late clock update or a missed attack does not shift later words. Off continues across clip boundaries. Restart manually rewinds and releases held notes.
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
python source/package.py
```

The dependency script fetches pinned sources into the Windows temporary directory. The build runs the native tests. JavaScript tests simulate the Live API and drawing calls. The patch generator overwrites the editable Angel.amxd in the repository root. Edit source/device.py to change the panel. Close any host using the compiled external before rebuilding.

## Releases

Each push builds and tests the device on GitHub Actions. Successful main builds publish a release. Other branches and tags publish prereleases. The Actions tab also supports manual rebuilds. Each build provides a bundled Angel.amxd, an editable Windows ZIP and SHA256SUMS.txt. The automated checks verify the archive contents without running Ableton Live.

## Credits

Angel uses [TalkIt_OSS](https://github.com/glebasos/TalkIt_OSS) and follows the voice order of [OpenTalkIt](https://github.com/glebasos/OpenTalkIt). See [third-party notices](NOTICE.md) for engine data and SDK credits.
