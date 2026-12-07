# Cumulus (BIG1990)

A Solina-style string ensemble for the Akai MPC. Original design: it is not an emulation or sample copy of any hardware. Dark panel, cream legends, six colour-coded section faders and walnut cheeks.

## Sound engine
- **Voices:** 16, fully polyphonic. Each note has one divide-down phase (16' saw); the 8' and 4' waves are locked to it, like the top-octave dividers of the old string machines.
- **Six sections:** Contrabass, Cello, Viola, Violin, Trumpet and Horn. Each has a **Level** fader, a **Tone** knob (its own low-pass) and a **Pan** knob. All notes of a section are summed before its filter (paraphonic), which is where the string-machine movement comes from.
- **Formant** shifts every section filter together, **Filter** and **Resonance** sit over the whole sound, and **Age** adds drift, hiss and dulling.
- **Envelopes:** Strings, Bass and Brass each have an Attack and a Release.
- **Keys:** **Layer** (all sections everywhere) or **Split** (Contrabass and Cello below the split note, the rest above).
- **Ensemble:** three-tap modulated delay with a slow and a fast LFO, **Mk 1** and **Mk 2** voicings, mix, depth and stereo width.
- **Vibrato** with rate, depth and delay (the mod wheel adds depth), tune, velocity and bend range.
- **Effects:** EQ, phaser, chorus, delay, reverb (Room / Hall / Plate / Shimmer), and **Flavour** (Radio / Phone / Tape).

## Programs (77)
Strings, layered and split sounds, brass, pads, vintage and lo-fi, cinematic and modern. Level-matched. Program Change or CC 3 selects a program.

## Install
Copy the "BIG1990 - VST - Cumulus" folder into a "VST2 Plugins" folder on your MPC drive. MPC OS 3.10.1 or later with External plugins enabled (Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support). Instrument: does not run on the MPC Sample.

## Build
Copy this folder to `plugins/Cumulus` in the MPC Plugin SDK and run `python3 tools/build.py plugins/Cumulus --target all`. `tools/gen_presets.py` writes `src/presets.inc`; `tools/make_cumulus_skin.py <params.json> <out dir>` writes the skin.

## 1.0.0
First release.
