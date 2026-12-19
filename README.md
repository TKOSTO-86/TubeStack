# TubeStack Bass – bass amp, pedalboard, cab & mic

VST3 + AU plugin and a standalone app from one JUCE codebase (macOS dmg via GitHub Actions, see below).

## Layout (signal-chain view, Darkglass-Ultimate style)
INPUT/TUNER -> 4 pedals -> AMP -> CAB & MIC -> 4 post effects -> OUTPUT/DI.
Click a tile to edit it; click the red LED on a pedal tile to bypass it.

## Amps (bass only) – each panel follows the real front-panel layout
- M-Pulse 600 style (Mesa-style): Gain, Bass, Mid, Treble, 5-band semi-parametric EQ (sweepable bands), Threshold/Ratio compressor, Solo, Master
- WalkAbout style (Mesa-style): Gain, Bass, Mid, Treble, 3-band semi-parametric EQ, DI level, Master
- M9 Carbine style (Mesa-style): Gain, Bass (+Deep), Mid, 5-position Voice, Treble, 9-band graphic EQ, compressor, Master
- LH500 style (Hartke-style): Volume, Bass, Mid, Treble, Bright, Limiter
- HA3500 style (Hartke-style): Pre-amp A (tube) + B (solid state), Compression, Contour Low/High, 10-band graphic EQ, Master
- Shuttle 6.0 style (Genz Benz-style): Gain, Volume, Bass, Mid + sweepable Mid Freq, Treble, LF Boost / Mid Scoop / HF Attack, Mute
- Streamliner 900 style (Genz Benz-style): Gain, Volume, Bass, Mid (220 Hz / 600 Hz / 2.5 kHz), Treble, Master, Hi Gain, Mute

## Cab & Mic
14 cabs (Mesa-, Hartke HyDrive-, Genz Benz NeoX-style, classic sealed/ported/fridge), 8 mics, mic position and
distance, tweeter level (on tweeter cabs), plus a Room/Ambience mic (Booth / Studio / Hall, level, distance, tone).

## Tuner & DI
Tuner: chromatic, adjustable reference pitch, mutes the output while on.
DI: Pre-EQ (clean after pedals) or Post-EQ (after the amp's preamp/EQ/compressor), level, DI/cab blend,
and Split mode (DI left, amp/cab right) for recording both.

## Pedals (36 slots types, 8 slots)
Noise Gate, Boss NS-2-style, Compressor, Boss CS-3-style, Clean Boost, DOD 250-style, SansAmp-style Bass Preamp DI,
Darkglass B7K-style, TS-style, Boss SD-1 / BD-2 / ODB-3 / DS-1-style, RAT-style, Fuzz Face / Muff-style fuzz,
Octaver, Boss OC-2-style, Wah, Mu-Tron-style Envelope Filter, Chorus, Boss CE-2 / CH-1-style, Flanger, Phaser,
Boss PH-3-style, Tremolo, Delay, Boss DD-3-style, Reverb, Acoustic Sim, Keys Sim, Lo-Fi, 3-Band EQ, Boss GEB-7-style EQ.

## Build a macOS .dmg
Push this folder to a GitHub repository; the workflow in `.github/workflows/build-mac.yml` builds on a macOS runner.
Download `TubeStack-macOS.dmg` from the run's Artifacts. Locally on a Mac: `bash scripts/build_mac.sh`.
The dmg is ad-hoc signed, not notarized: right-click > Open on first launch.

## Notes
- Everything is generic DSP (no samples/IRs): "-style" voicings based on each product's published controls and specs,
  not circuit-exact clones. Rename models if you distribute publicly.
- Keys Sim / Octaver track pitch monophonically. Pedals sit outside the amp's oversampling.
