# Bliss Phil

A free blissed-out keys synth from **Upgraded**. Soft old organ, warm plucks and a breath of air, through a spinning Leslie, tape warble and a big lush reverb.

One big knob: **Bliss**. Turn it up and the tone opens, the release gets longer, the Leslie starts to swirl, the tape wobbles more and the whole thing washes out into the reverb. Double-click any knob to reset it.

- **Drawbars** (Deep, Body, Shine): pull down for more, 0 to 8 like a real organ. Deep is the 16' sub, Body is the 8' and 4', Shine is the top drawbars.
- **Leslie** (Slow / Fast): the rotating speaker. It speeds up and slows down gradually like a real cabinet. The mod wheel also switches it to fast.
- **Organ**, **Pluck**: how much of each sound. Every note plays both, so turn one down to hear the other on its own.
- **Air**: breath on each note, plus tape hiss and record crackle while you play.
- **Warble**: tape wow and flutter, slightly out of tune in the good way.
- **Volume**: output level.

Responds to velocity, sustain pedal, pitch bend (2 semitones) and the mod wheel.

## Installing (Windows)

Unzip `Bliss-Phil-Windows.zip` (from bringthebeatmack.com or the repo's Releases page) and move the `Bliss Phil.vst3` folder into `C:\Program Files\Common Files\VST3`. Then in Ableton: Options > Preferences > Plug-ins, make sure "Use VST3 Plug-In System Folders" is on, then press Rescan. It shows up under Instruments.

## Installing (Mac)

1. Unzip `Bliss-Phil-Mac.zip`.
2. Move `Bliss Phil.vst3` into `/Library/Audio/Plug-Ins/VST3` and `Bliss Phil.component` into `/Library/Audio/Plug-Ins/Components`.
3. The plugin is not signed with an Apple Developer ID yet, so macOS will block it at first. In Terminal run:
   `sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Bliss Phil.vst3" "/Library/Audio/Plug-Ins/Components/Bliss Phil.component"`
4. Rescan plugins in Ableton (or restart Logic).

## Tuning

All the sound-shaping numbers (what the Bliss knob does, Leslie speeds, reverb, warble) are in the `Tuning` block at the top of `Source/BlissEngine.h`.

## Building it yourself

Needs CMake and Visual Studio 2022 (or newer). JUCE downloads automatically.

```
cmake -B build -A x64
cmake --build build --config Release --target BlissPhil_VST3
```
