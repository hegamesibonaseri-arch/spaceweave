# Bespoke 3D Studio & Concert Hall Interior Assets (`BinaryData`)

All 10 bespoke photorealistic 3D acoustic room renders (`1400 x 600`, `21:9` widescreen) are stored here and compiled directly into the native JUCE plugin binary via `juce_add_binary_data(SpaceweaveAssets ...)` in `CMakeLists.txt`, as well as loaded at full resolution by `index.html` on GitHub Pages.

## Included Presets

1. `cutaway_01_strings_legato_hall.jpg` — Classic European Concert Hall
2. `cutaway_02_strings_shorts_ostinato.jpg` — Modern Tight Orchestral Scoring Stage
3. `cutaway_03_brass_winds_stage_hall.jpg` — Large Hollywood Film Scoring Stage
4. `cutaway_04_percussion_pulses_tight_room.jpg` — Damped Percussion Tracking Studio
5. `cutaway_05_lead_dialogue_comedy_dry_room.jpg` — Close ADR / Foley Booth
6. `cutaway_06_choir_pads_wide_hall.jpg` — Vaulted Gothic Stone Cathedral
7. `cutaway_07_vocal_intimate_close.jpg` — Warm Walnut Vocal Isolation Booth
8. `cutaway_08_vocal_pop_hybrid_lead.jpg` — Modern Live Studio & Plate Room
9. `cutaway_09_vocal_anthem_emotional_swell.jpg` — Grand Arena Concert Hall
10. `cutaway_10_vocal_rhythmic_staccato.jpg` — Tight Concrete Echo Chamber

## Replacing Artwork

To swap any room render, overwrite the matching filename above (recommended `1400 x 600` baseline JPEG at ~85% quality). `CMakeLists.txt`, `Source/PluginEditor.cpp`, and `index.html` will automatically pick up the replacement with zero code changes.
