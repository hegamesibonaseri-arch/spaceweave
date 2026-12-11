# SPACEWEAVE — Scoring Stage Room + Hall & Emotion Level Rider

**SPACEWEAVE** is a hardware-inspired dual-engine studio reverb and emotion-driven level rider designed for orchestral mockups, film scoring, and modern vocal production. This repository ships both:

1. **Interactive WebAudio Console Prototype (`index.html`)** — Ready for instant live preview on **GitHub Pages** with all 10 bespoke 3D photorealistic architectural spaces with interactive ray-tracing overlays, real-time WebAudio DSP, DAW timeline simulator, and full-window curve editor.
2. **Native C++17 / JUCE 8 Audio Plugin (`Source/` + `CMakeLists.txt`)** — Compiles directly to **VST3**, **AU** (macOS), and **Standalone** with `AudioPlayHead` DAW timeline sync, `BinaryData` bundled cutaway images, and automated GitHub Actions CI + `pluginval` QA.

---

## DSP Signal Flow

```text
Input (L/R)
  │
  ├──► [Dry Path] ──────────────────────────────────────────────────────┐
  │                                                                     │
  └──► ZDF TPT Pre-HPF (40-800 Hz) ──► ZDF TPT High-Shelf (6.5 kHz)                     │
            │                                                           │
            ▼                                                           │
       Pre-Reverb Sibilance De-Esser (5.5-8.5 kHz Split-Band GR)        │
            │                                                           │
            ▼                                                           │
       Pre-Delay (0-120 ms, Lagrange3rd)                                             │
            │                                                           │
            ├──► [16-Tap ER + 4x4 Householder Room] ┐                       │
            │                                   ├──► Equal-Power Blend  │
            └──► [8x8 Modulated Hadamard FDN Hall] ┘                       │
                                                │                       │
                                                ▼                       │
                                   4-Band Dynamic De-Mud EQ             │
                                (220 Hz / 480 Hz / 1.8 kHz / 5.2 kHz)   │
                                                │                       │
                                                ▼                       │
                              Lead Ducking + Emotion Level Rider        │
                              (DAW PPQ Synced Live Write / Read-Edit)   │
                                                │                       │
                                                ▼                       ▼
                                        [100% Wet Bus / Insert Mix] ──► Output (L/R)
```

---

## Repository Structure

```text
spaceweave/
├── index.html                           # Self-contained WebAudio studio console (GitHub Pages entry)
├── CMakeLists.txt                       # JUCE 8 CMake build (VST3 / AU / Standalone + BinaryData)
├── Source/
│   ├── DspChain.h                       # Allocation-free, chunk-safe C++17 DSP engine
│   ├── RealtimeFilters.h                # Zero-alloc ZDF SVF HPF/HiShelf, Fast log2/exp2, 6-Stage 2x Polyphase Limiter, NaN Guard
│   ├── ModulatedFdnHall.h               # Calibrated 8x8 Modulated Hadamard FDN Hall (prime-snapped, 6.5kHz bilinear shelf)
│   ├── StageRoomEngine.h                # 16-tap stereo ER + 4x4 Modulated Householder Room FDN
│   ├── TimelineCurveEngine.h            # AudioPlayHead PPQ DAW timeline curve engine + ValueTree sync
│   ├── PluginProcessor.h / .cpp         # JUCE AudioProcessor + immutable APVTS parameters
│   └── PluginEditor.h / .cpp            # Hardware rack GUI + BinaryData cutaways + Curve Editor Modal
├── assets/
│   └── cutaways/                        # 10 bespoke 3D studio & concert hall interior JPEGs (1400x600, 21:9) compiled into BinaryData
│       ├── cutaway_01_strings_legato_hall.jpg
│       ├── ...
│       └── cutaway_10_vocal_rhythmic_staccato.jpg
├── Tests/
│   └── DspUnitTests.cpp                 # Standalone C++17 RT60, Hadamard, Filter & Timeline unit tests
└── .github/
    └── workflows/
        ├── build-plugin.yml             # Windows & macOS VST3/AU/Standalone CI + pluginval Level 5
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
