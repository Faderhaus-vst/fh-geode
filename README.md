# FH Geode

A resonator that tunes any sound to a chord or scale (VST3 effect, Windows and Linux) by Faderhaus. Drums, noise, vocals or basses become tonal and melodic.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

![FH Geode](docs/screenshot.png)

Part of [Faderhaus](https://github.com/Faderhaus-vst/faderhaus), the free open-source plugin suite. The easiest way to install it is the Faderhaus app.

## What it does

- **Chord**: root note plus 21 chords and scales, or play the notes over **MIDI**. **Key Link** takes over the key from FH Key Finder
- **Octave, Spread, Attack, Decay**: from short plucks to slow swells of up to 10 s
- **Arp**: up, random or whole chord in rhythm, free or in sync with the song
- **Overtones**: Spacing squeezes or stretches them, Drift lets them wander, Shift moves them in Hz
- **Motion**: every overtone pulses on its own or all in one beat (Unison)
- **Filter**: Low, High, Q, Tilt. **Scoop** removes the chord notes from the dry signal to make room

Drag the Low and High handles in the display. Zero latency. English by default, German can be set in the Faderhaus app.

## Build

Requirements: Windows 10/11, Visual Studio 2022 (Desktop development with C++), CMake 3.22 or newer, Git.

```
git clone --recursive https://github.com/Faderhaus-vst/fh-geode.git
cd fh-geode
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

On Linux, JUCE needs `linux/patches/juce-9.0.5.patch` from Faderhaus-vst/faderhaus.

## License

FH Geode is licensed under the [GNU Affero General Public License v3.0](LICENSE).

Third-party code: [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 / commercial dual licence) as a git submodule in `libs/JUCE`; JUCE bundles the Steinberg VST3 SDK (MIT).
Fonts: Marcellus and Source Sans 3 (SIL Open Font License, see `Resources/fonts` and `design/fonts`).
