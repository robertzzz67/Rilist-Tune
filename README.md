# NeonTune – MetaTune-style auto-tune (JUCE 8, VST3 / AU / Standalone)

## Structure
```
CMakeLists.txt
Assets/face.png            <- your face drawing (recoloured for the dark UI)
Source/PitchDetector.h     YIN pitch detection (no JUCE)
Source/PitchShifter.h      PSOLA-style formant-preserving shifter (no JUCE)
Source/ScaleEngine.h       scales / custom mask / nearest note (no JUCE)
Source/Retuner.h           speed, negative speed, stabilizer, sustain (no JUCE)
Source/VocalFX.h           Heat + Doubler (no JUCE)
Source/PluginProcessor.*   APVTS, audio thread, presets, lock-free telemetry
Source/PluginEditor.*      orb, pitch graph, piano roll, knobs
```

## Build – Windows (for FL Studio)
1. Install: Visual Studio 2022 (workload "Desktop development with C++"), CMake 3.22+, Git.
2. In a terminal inside this folder:
```
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```
   (the first configure downloads JUCE, ~1-2 min)
3. The VST3 is copied automatically to `C:\Program Files\Common Files\VST3\NeonTune.vst3`
   (run the terminal as Administrator, or copy it manually from
   `build\NeonTune_artefacts\Release\VST3\`).
4. FL Studio: *Options > Manage plugins > Find installed plugins* (Verify plugins), then add
   "NeonTune" from the plugin database (Installed > Effects > VST3) on a mixer insert.

## Build – macOS
```
cmake -B build -G Xcode && cmake --build build --config Release
```

## Using Projucer instead of CMake
Create an Audio Plug-In project "NeonTune", format VST3, add `Source/*.h/.cpp` to it,
add `Assets/face.png` as a resource (it must be called `face_png` in BinaryData),
module list: juce_audio_utils (+ dependencies), C++17. Delete the generated Processor/Editor files.

## Notes / honest limitations
* The DSP headers were compiled and tested outside JUCE (225 Hz -> 220.0 Hz, -144 dB error at ratio 1,
  doubler mono-sum exact). The JUCE parts (processor/editor) were written for JUCE 8.0.6 but NOT compiled
  here – if the compiler complains, send the error text and it gets fixed fast.
* Latency: ~2 x period of the lowest voice = ~18 ms (85 Hz) or ~12 ms (Low Latency, voices > 140 Hz).
  It is reported to the host (FL Studio compensates automatically).
* Processing is mono (L+R summed) – built for vocals.
* "Negative Speed" is our own interpretation (zero smoothing + early note switching), the real
  MetaTune algorithm is proprietary. Same for the exact feel of Stabilizer/Sustain.
* Heat is not oversampled (add juce::dsp::Oversampling for extra-clean high drive).
* Clicking a piano key switches the scale to Custom and toggles that note.

## Build without installing anything (GitHub Actions)
1. Create a free GitHub account and a new repository, upload the contents of this folder
   (including the hidden `.github` folder).
2. Open the *Actions* tab -> "Build NeonTune (Windows VST3)" -> wait ~5-10 min.
3. Download the `NeonTune-VST3` artifact, unzip it and put `NeonTune.vst3` in
   `C:\Program Files\Common Files\VST3`. Then rescan plugins in FL Studio.
