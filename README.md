# TubeStack – amp, pedalboard, cab & mic (guitar & bass)

VST3 + AU plugin and a standalone app from one JUCE codebase.

## Build a macOS .dmg
Option A – on a Mac:

    xcode-select --install        # once
    brew install cmake            # once
    bash scripts/build_mac.sh     # produces TubeStack-macOS.dmg (universal: Apple Silicon + Intel)

Option B – no Mac setup: push this folder to a GitHub repository. The workflow in
`.github/workflows/build-mac.yml` builds on a macOS runner; download `TubeStack-macOS.dmg`
from the run's Artifacts.

The DMG is ad-hoc signed, not notarized. On first launch use right-click > Open, or run the
`xattr -cr ...` command written in the DMG's "READ ME FIRST.txt".

Other platforms: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release -j`

## What's inside
**Amp tab** – 5 models: Tube Stack Guitar, Tube Stack Bass, and three Mesa-style bass voicings
(M-Pulse style warm class-D, Carbine style modern/tight, Big Block style heavy). Input, Gain, Bass,
Mid, Treble, Presence, Power, Sag, Output, Bright, Shape and a 5-band graphic EQ.
**Pedals tab** – 4 pedals before the amp + 4 effects after the cab. Each slot can hold: Noise Gate,
Compressor, Clean Boost, Overdrive, Distortion, Fuzz, Octaver, Wah, Envelope Filter, Chorus, Flanger,
Phaser, Tremolo, Delay (ping-pong), Reverb, Acoustic Sim, Keys Sim, Lo-Fi, 3-Band EQ.
**Cab & Mic tab** – 10 cabinets (5 guitar, 5 bass) x 4 microphone types, plus mic position and distance.

Notes
- Everything is modelled with generic DSP (no samples/IRs), so these are "-style" voicings, not
  circuit-exact clones. Model and pedal names refer to the classic gear they take inspiration from;
  rename them if you plan to distribute the plugin publicly.
- Keys Sim and Octaver track pitch monophonically: best with bass or single notes.
- Pedals sit outside the amp's 4x oversampling, so extreme fuzz/distortion settings can alias a little.

## Standalone
Options > Audio/MIDI Settings, choose your interface, untick "Mute audio input". Use headphones.
