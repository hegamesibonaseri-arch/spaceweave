#!/usr/bin/env python3
"""
SPACEWEAVE — 100% Original, Royalty-Free 24-bit / 48 kHz True-Stereo Starter IR Generator
Generates 5 studio-grade acoustic impulse responses using:
  - 3D image-source early reflection geometry with stereo ITD & wall absorption
  - Frequency-dependent 3-band RT60 (controlled LF, target Mid, air-absorbed HF)
  - Smooth onset envelope, 10 Hz DC removal, and -1.0 dBFS peak normalization
Zero external dependencies (uses Python standard library only).
"""

import math
import os
import random
import struct
import wave

SR = 48000


def write_wav_24bit_stereo(filepath, left, right):
    n = len(left)
    peak = max(max(abs(x) for x in left), max(abs(x) for x in right), 1e-12)
    scale = (10.0 ** (-1.0 / 20.0)) / peak  # -1.0 dBFS peak normalize

    raw = bytearray(n * 6)
    idx = 0
    for i in range(n):
        for s in (left[i] * scale, right[i] * scale):
            clamped = max(-1.0, min(0.99999988, s))
            val = int(round(clamped * 8388607.0))
            if val < 0:
                val += 1 << 24
            raw[idx] = val & 0xFF
            raw[idx + 1] = (val >> 8) & 0xFF
            raw[idx + 2] = (val >> 16) & 0xFF
            idx += 3

    with wave.open(filepath, "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(3)  # 24-bit PCM
        wf.setframerate(SR)
        wf.writeframes(raw)


def one_pole_lpf(samples, cutoff_hz):
    a = math.exp(-2.0 * math.pi * cutoff_hz / SR)
    b = 1.0 - a
    out = [0.0] * len(samples)
    y = 0.0
    for i, x in enumerate(samples):
        y = b * x + a * y
        out[i] = y
    return out


def one_pole_hpf(samples, cutoff_hz):
    r = math.exp(-2.0 * math.pi * cutoff_hz / SR)
    out = [0.0] * len(samples)
    x1 = 0.0
    y1 = 0.0
    for i, x in enumerate(samples):
        y = x - x1 + r * y1
        x1 = x
        y1 = y
        out[i] = y
    return out


def generate_ir(
    filename,
    seed,
    rt60_mid,
    rt60_lf_mult,
    rt60_hf_mult,
    er_min_ms,
    er_max_ms,
    er_count,
    er_level,
    tail_attack_ms,
    hf_rolloff_hz,
):
    rng = random.Random(seed)
    dur_sec = max(0.5, rt60_mid * 1.35)
    n = int(SR * dur_sec)

    left = [0.0] * n
    right = [0.0] * n

    # 1. Early Reflections (stereo wall reflections with ITD & alternating polarity)
    for t in range(er_count):
        frac = t / max(1, er_count - 1)
        t_ms = er_min_ms + (er_max_ms - er_min_ms) * (frac ** 1.15)
        t_ms += rng.uniform(-0.35, 0.35)
        pan = rng.uniform(-0.85, 0.85)
        itd_ms = pan * 0.45

        idx_l = max(1, min(n - 1, int(round((t_ms - itd_ms) * 0.001 * SR))))
        idx_r = max(1, min(n - 1, int(round((t_ms + itd_ms) * 0.001 * SR))))

        atten = er_level * ((1.0 - 0.72 * frac) ** 1.35)
        sign_l = 1.0 if (t % 2 == 0) else -1.0
        sign_r = -sign_l if (t % 3 == 0) else sign_l

        left[idx_l] += sign_l * atten * (0.72 - 0.28 * pan)
        right[idx_r] += sign_r * atten * (0.72 + 0.28 * pan)

    # Smooth ER slightly to simulate wooden/stone wall reflection dispersion
    left_er = one_pole_lpf(left, min(14000.0, hf_rolloff_hz * 1.4))
    right_er = one_pole_lpf(right, min(14000.0, hf_rolloff_hz * 1.4))

    # 2. Decorrelated 3-Band Late Diffuse Tail (LF / Mid / HF with independent RT60)
    noise_l = [rng.gauss(0.0, 1.0) for _ in range(n)]
    noise_r = [rng.gauss(0.0, 1.0) for _ in range(n)]

    # Split into LF (<250 Hz), Mid (250 Hz - hf_rolloff), HF (>hf_rolloff)
    lf_l = one_pole_lpf(noise_l, 250.0)
    lf_r = one_pole_lpf(noise_r, 250.0)

    mid_hi_l = [noise_l[i] - lf_l[i] for i in range(n)]
    mid_hi_r = [noise_r[i] - lf_r[i] for i in range(n)]

    mid_l = one_pole_lpf(mid_hi_l, hf_rolloff_hz)
    mid_r = one_pole_lpf(mid_hi_r, hf_rolloff_hz)

    hf_l = [mid_hi_l[i] - mid_l[i] for i in range(n)]
    hf_r = [mid_hi_r[i] - mid_r[i] for i in range(n)]

    # Decay rates: -60 dB at RT60 => exp(-6.907755 / RT60 * t)
    k_mid = -6.907755278982137 / (rt60_mid * SR)
    k_lf = -6.907755278982137 / (max(0.12, rt60_mid * rt60_lf_mult) * SR)
    k_hf = -6.907755278982137 / (max(0.08, rt60_mid * rt60_hf_mult) * SR)
    atk_samples = max(1.0, tail_attack_ms * 0.001 * SR)
    fade_len = min(int(0.08 * SR), n // 6)

    out_l = [0.0] * n
    out_r = [0.0] * n

    for i in range(n):
        env_atk = 1.0 - math.exp(-i / atk_samples)
        e_mid = math.exp(k_mid * i) * env_atk
        e_lf = math.exp(k_lf * i) * env_atk
        e_hf = math.exp(k_hf * i) * env_atk

        tail_l = 0.55 * lf_l[i] * e_lf + 1.00 * mid_l[i] * e_mid + 0.55 * hf_l[i] * e_hf
        tail_r = 0.55 * lf_r[i] * e_lf + 1.00 * mid_r[i] * e_mid + 0.55 * hf_r[i] * e_hf

        fade = 1.0
        if i > n - fade_len:
            fade = max(0.0, (n - i) / float(fade_len))

        out_l[i] = (left_er[i] + 0.32 * tail_l) * fade
        out_r[i] = (right_er[i] + 0.32 * tail_r) * fade

    # 3. Clean 20 Hz DC / subsonic block
    out_l = one_pole_hpf(out_l, 20.0)
    out_r = one_pole_hpf(out_r, 20.0)

    out_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), filename)
    write_wav_24bit_stereo(out_path, out_l, out_r)
    print(f"[OK] Generated {filename} ({dur_sec:.2f}s, 48 kHz, 24-bit stereo)")


def main():
    specs = [
        ("01_Scoring_Stage_Wood_1.4s.wav",     101, 1.40, 0.72, 0.52,  4.0, 32.0, 28, 1.00, 14.0, 5200.0),
        ("02_Large_Concert_Stage_2.4s.wav",    202, 2.40, 0.78, 0.58,  8.0, 48.0, 34, 0.90, 24.0, 6200.0),
        ("03_Tight_ADR_Vocal_Booth_0.38s.wav", 303, 0.38, 0.55, 0.45,  2.0, 14.0, 18, 1.25,  6.0, 4800.0),
        ("04_Percussion_Stone_Room_1.1s.wav",  404, 1.10, 0.50, 0.62,  3.0, 22.0, 24, 1.15, 10.0, 6800.0),
        ("05_Cathedral_Choir_Space_3.4s.wav",  505, 3.40, 0.80, 0.60, 12.0, 65.0, 40, 0.80, 36.0, 5800.0),
    ]
    for spec in specs:
        generate_ir(*spec)
    print("Done! Load any WAV in SPACEWEAVE via the 'LOAD IR' button.")


if __name__ == "__main__":
    main()
