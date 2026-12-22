# FH Voice Changer

A voice changer (VST3, Windows) by Faderhaus. Pitch and formants move separately, so a voice can get higher
without turning into a chipmunk - or bigger without getting lower.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

- **Morph pad:** drag pitch (±24 st, up/down) and formant (±12 st, left/right) at once; snaps to semitones (Shift = free).
- **Modes:** Clean, Robot (monotone C3 + pitch, ring modulator), Monster (sub octave, drive), Chipmunk, Gender (tone
  follows the formant), Radio (phone band, grit, crackle), Alien (wobble, high ring mod, stereo comb). Character sets how strong.
- **Presets:** Robot, Deep Monster, Chipmunk, Alien, Female to Male, Male to Female, Giant Kid, Walkie-Talkie, Old Phone.
- Latency 25 ms (reported to the host). English by default, German in Faderhaus; light and dark; scalable window.

## Build

```
cmake -S . -B build -A x64
cmake --build build --config Release
build\PbVoiceChangerTest_artefacts\Release\PbVoiceChangerTest.exe
```

`kit/` and `design/` are copies of the shared plugin kit and design system.
