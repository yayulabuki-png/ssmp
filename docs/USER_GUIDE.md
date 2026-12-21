# PianoSynth (Piano-SSM XL) – User Guide

Windows x64, Standalone and VST3. Requires a CPU with AVX2 + FMA3 for the fast kernel (otherwise a slow scalar
reference is used and the LCD says so). Models are in `models/` next to the exe (VST3: `Contents/Resources/models`).
Nothing is downloaded at run time.

## Sample rates
The pretrained models exist for 16, 24 and 44.1 kHz. Default is XL @ 44.1 kHz. Any other device rate shows
`ERROR` on the LCD and outputs silence (no resampling). In the Standalone use AUDIO > SET 44.1 kHz.

## Menus
- MAIN: model, recording year, mix of Piano-SSM / additive / resonance layers.
- MODEL: model and year selection, file and kernel information.
- HYBRID: additive layer (inharmonicity B, partial count, brightness, thickness, hardness, decay, attack,
  release, hammer, noise, detune, beating, morph, stereo width).
- HARMONICS: per partial (1-16) ratio (0 = automatic `n*sqrt(1+B n^2)`), amplitude, phase and detune.
- RESONANCE: soundboard (low/high) and string resonance levels.
- PRESETS: factory presets, save/load `.pssmpreset` files (default folder `Documents/PianoSynth/Presets`).
- MIDI: pedal state, MIDI RESET, device list. CC64 sustain, CC66 sostenuto, CC67 soft, CC120/121/123.
- AUDIO: device settings (Standalone), WAV recording at 16 or 24 bit into `Documents/PianoSynth/Recordings`.

## Licences
Model weights are CC BY-NC-SA 4.0 (non-commercial). See ThirdPartyLicenses/NOTICE.md.
