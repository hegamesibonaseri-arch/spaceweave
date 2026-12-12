# SPACEWEAVE — Scoring Stage Room + Hall / Plate / Bloom & Emotion Level Rider

**SPACEWEAVE** is a hardware-inspired multi-topology studio reverb and emotion-driven level rider designed for orchestral mockups, film scoring, and modern vocal production. This repository ships both:

1. **Interactive WebAudio Console Prototype (`index.html`)** — Ready for instant live preview on **GitHub Pages** with all 10 bespoke 3D photorealistic architectural spaces with interactive ray-tracing overlays, real-time WebAudio DSP, DAW timeline simulator, and full-window curve editor.
2. **Native C++17 / JUCE 8 Audio Plugin (`Source/` + `CMakeLists.txt`)** — Compiles directly to **VST3**, **AU** (macOS), and **Standalone** with a machined-aluminum 3D rack faceplate, **Hall / Dattorro Plate / Bloom** engines, **250 Hz LF + 6.5 kHz HF loop damping**, **BPM-synced Stereo Delay**, **+12st Shimmer**, optional **Zero-Latency Convolution Scoring-Stage IR Loader**, **Detachable Leveling Curve Window**, `AudioPlayHead` DAW timeline sync, `BinaryData` bundled cutaway images, and automated GitHub Actions CI + `pluginval` QA.

---

## DSP Signal Flow

```text
Input (L/R)
  │
  ├──► [Dry Path] ───────────────────────────────────────────────────────────────────┐
  │                                                                                  │
  └──► ZDF TPT Pre-HPF (40-800 Hz) ──► ZDF TPT High-Shelf (6.5 kHz)                  │
            │                                                                        │
            ▼                                                                        │
       Pre-Reverb Sibilance De-Esser (5.5-8.5 kHz Split-Band GR)                     │
            │                                                                        │
            ▼                                                                        │
       Pre-Delay (0-120 ms, Lagrange3rd, 20 ms Hall onset compensation)              │
            │                                                                        │
            ├──► [Layer 1: 16-Tap ER + 4x4 Householder Room OR Loaded IR] ┐          │
            │                                                             ├──► +7 dB │
            ├──► [Layer 2: 8x8 FDN Hall / Dattorro Plate / Bloom Hall]   ─┘   Blend  │
            │                                                                   │    │
            └──► [Parallel BPM-Synced Stereo Delay] ──────────────► (+) ◄───────┘    │
                                                                     │               │
                                                                     ▼               │
                                                      Wet-Only +12st Shimmer Layer   │
                                                                     │               │
                                                                     ▼               │
                                                       4-Band Dynamic De-Mud EQ      │
                                                    (220 / 480 / 1.8k / 5.2 kHz)     │
                                                                     │               │
                                                                     ▼               │
                                                  Lead Ducking + Emotion Level Rider │
                                                 (Detachable DAW PPQ Curve Editor)   │
                                                                     │               │
                                                                     ▼               │
                                                  10 Hz DC Blocker + 2x HIIR Limiter │
                                                                     │               │
                                                                     ▼               ▼
                                                     [Insert Mix / 100% Wet Bus] ──► Output (L/R)
```

---

## Repository Structure

```text
spaceweave/
├── index.html                           # Self-contained WebAudio studio console (GitHub Pages entry)
├── SPACEWEAVE-Interactive-Manual.html   # Interactive HTML user manual & studio reference
├── CMakeLists.txt                       # JUCE 8 CMake build (VST3 / AU / Standalone + BinaryData)
├── Source/
│   ├── DspChain.h                       # Allocation-free, chunk-safe, NaN-proof C++17 DSP engine
│   ├── RealtimeFilters.h                # Zero-alloc ZDF SVF HPF/HiShelf, Fast log2/exp2, 6-Stage 2x Polyphase Limiter
│   ├── ModulatedFdnHall.h               # 8x8 Hadamard FDN Hall (prime-snapped, 6.5 kHz HF + 250 Hz LF damping, Bloom)
│   ├── StageRoomEngine.h                # 16-tap stereo ER + 4x4 Householder Room (0.22s floor, LF damping, Stage Depth)
│   ├── DattorroPlateEngine.h            # Jon Dattorro (1997) Figure-8 Plate reverb for percussion, keys & vocals
│   ├── CreativeEffectsEngine.h          # Parallel BPM-synced Stereo Delay & wet-only +12st Shimmer layer
│   ├── ConvolutionStageEngine.h         # Optional zero-latency partitioned Convolution IR loader for Layer 1
│   ├── TimelineCurveEngine.h            # AudioPlayHead PPQ DAW timeline curve engine + ValueTree sync
│   ├── PluginProcessor.h / .cpp         # JUCE AudioProcessor + AU-compliant APVTS parameters + 10 factory presets
│   └── PluginEditor.h / .cpp            # 3D hardware rack GUI, Conditioning / Space & FX bay, Detachable Curve Window
├── assets/
│   └── cutaways/                        # 10 bespoke 3D studio & concert hall interior JPEGs compiled into BinaryData
│       ├── cutaway_01_strings_legato_hall.jpg
│       ├── ...
│       └── cutaway_10_vocal_rhythmic_staccato.jpg
├── Tests/
│   ├── DspUnitTests.cpp                 # Standalone C++17 RT60, Hadamard, Plate, Delay, Shimmer & NaN unit tests
│   └── DspChainIntegrationTests.cpp     # Headless JUCE DspChain integration tests (SR down-switch, bus layouts, bypass)
└── .github/
    └── workflows/
        ├── build-plugin.yml             # Windows (self-hosted) & macOS VST3/AU/Standalone CI + pluginval Level 5
        └── deploy-pages.yml             # Automatic GitHub Pages deploy for index.html
```

---

## Quick Start: Live Web Prototype (GitHub Pages)

1. Push this repository to GitHub (branch `main`).
2. In your GitHub repo, open **Settings → Pages → Build and deployment → Source** and select **GitHub Actions**.
3. The included `.github/workflows/deploy-pages.yml` automatically publishes `index.html` to `https://<your-username>.github.io/<repo-name>/`.

---

## Building the Native Plugin Locally (VST3 / AU / Standalone)

### Prerequisites
- CMake `3.22+`
- C++17 compiler (Visual Studio 2022 on Windows, Xcode 15+ on macOS)
- Internet access on first configure (CMake automatically fetches **JUCE 8.0.4** via `FetchContent` if no local `JUCE/` folder exists)

### Build Commands

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Built binaries appear in `build/Spaceweave_artefacts/Release/`:
- **VST3:** `VST3/SPACEWEAVE.vst3`
- **AU (macOS):** `AU/SPACEWEAVE.component`
- **Standalone:** `Standalone/SPACEWEAVE`

### Automated Validation (`pluginval`)

```bash
pluginval --strictness-level 5 --validate-in-process build/Spaceweave_artefacts/Release/VST3/SPACEWEAVE.vst3
```

---

## Customizing Cutaway Artwork

Replace any of the 10 JPEGs inside `assets/cutaways/` keeping the exact filenames (`cutaway_01_*.jpg` through `cutaway_10_*.jpg`). On your next `git push`, GitHub Actions automatically recompiles them into `BinaryData` inside the VST3/AU/Standalone builds.
