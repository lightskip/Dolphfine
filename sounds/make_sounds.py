"""Synthesize Dolphfine cues and measure the exported PCM."""
import wave
from pathlib import Path

import numpy as np

RATE = 16000
ROOT = Path(__file__).resolve().parent


def envelope(t, attack, release):
    edge = np.minimum(t / attack, (t[-1] - t) / release)
    return np.sin(np.pi / 2 * np.clip(edge, 0, 1)) ** 2


def tone(freq):
    phase = 2 * np.pi * np.cumsum(freq) / RATE
    return np.sin(phase) + 0.11 * np.sin(2 * phase)


def drop(t, base, rise, decay):
    freq = base + rise * (1 - np.exp(-t / (decay * 0.48)))
    return tone(freq) * np.exp(-t / decay) * envelope(t, 0.002, 0.009)


def spray(t, rng):
    noise = rng.normal(size=t.size)
    hz = np.fft.rfftfreq(t.size, 1 / RATE)
    band = np.exp(-((hz - 2370) / 950) ** 2)
    return np.fft.irfft(np.fft.rfft(noise) * band, n=t.size)


def whistle(t, knots, pitches):
    contour = np.interp(t / t[-1], knots, pitches)
    vibrato = 16 * np.sin(2 * np.pi * 9 * t)
    return tone(contour + vibrato) * envelope(t, 0.023, 0.055)


def synthesize(rng):
    t = np.arange(800 * 16) / RATE
    move = t[:384]
    yield "move", -20, drop(move, 1130, 430, 0.006)

    tab = t[:1088]
    swish = spray(tab, rng) * envelope(tab, 0.018, 0.038)
    yield "tab", -15, 0.54 * swish + drop(tab, 760, 510, 0.022)

    tap = t[:864]
    click = spray(tap, rng) * np.exp(-tap / 0.004) * envelope(tap, 0.001, 0.006)
    yield "toggle", -15, drop(tap, 1320, -330, 0.012) + 0.65 * click

    bloop = t[:1728]
    yield "enter", -12, drop(bloop, 680, 720, 0.041)
    yield "back", -12, drop(bloop, 1400, -720, 0.041)

    done = np.zeros(8160)
    done[:3200] = whistle(t[:3200], [0, 0.55, 1], [940, 1830, 1530])
    done[3680:] = whistle(t[:4480], [0, 0.65, 1], [1420, 2470, 2050])
    yield "done", -9, done

    low = t[:4320]
    error = tone(740 - 190 * np.sin(np.pi * low / (2 * low[-1])))
    yield "error", -9, error * envelope(low, 0.024, 0.16)

    start = whistle(t, [0, 0.23, 0.48, 0.81, 1], [930, 2200, 1680, 2730, 1250])
    splash = t[:3200]
    start[:3200] += 0.68 * spray(splash, rng) * envelope(splash, 0.012, 0.17)
    for offset in (320, 960, 1720):
        start[offset:offset + 960] += 0.27 * drop(t[:960], rng.uniform(900, 1500), 520, 0.018)
    yield "start", -9, start


def write_wav(name, level, signal):
    scale = 32768 * 10 ** (level / 20) / np.max(np.abs(signal))
    pcm = np.rint(signal * scale).astype("<i2")
    with wave.open(str(ROOT / (name + ".wav")), "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(pcm.tobytes())


def measure(name, target):
    with wave.open(str(ROOT / (name + ".wav")), "rb") as wav:
        assert (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) == (1, 2, RATE)
        samples = np.frombuffer(wav.readframes(wav.getnframes()), "<i2").astype(float)
    peak = 20 * np.log10(np.max(np.abs(samples)) / 32768)
    hz = np.fft.rfftfreq(samples.size, 1 / RATE)
    power = np.abs(np.fft.rfft(samples)) ** 2
    # Interior bins represent both positive and negative frequencies.
    power[1:-1] *= 2
    share = 100 * power[(hz >= 500) & (hz <= 4500)].sum() / power.sum()
    duration = samples.size / 16
    row = f"| {name}.wav | {duration:g} | {target} | {peak:.3f} | {samples[0]:g} | {samples[-1]:g} | {share:.2f}% |"
    return duration, row


def main():
    cues = list(synthesize(np.random.default_rng(42)))
    for cue in cues:
        write_wav(*cue)
    results = [measure(name, level) for name, level, _ in cues]
    total = sum(duration for duration, _ in results)
    lines = [
        "# Dolphfine UI sounds", "",
        f"All eight WAVs are mono, 16-bit PCM at 16,000 Hz. Total duration is **{total:g} ms** against a 2,100 ms limit.", "",
        "| File | Length (ms) | Target (dBFS) | Peak (dBFS) | First sample | Last sample | Energy in 500–4500 Hz |",
        "|---|---:|---:|---:|---:|---:|---:|",
        *(row for _, row in results), "",
        "Measurements use the saved PCM. Peak uses 32768 as full scale. Energy share uses the squared FFT magnitudes of the entire file, including both band edges.", "",
        "I could not hear the sounds. The water and dolphin character, audible clicks, comfort at 14 moves per second and playback on the Cardputer speaker remain unverified.",
    ]
    (ROOT / "REPORT.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

