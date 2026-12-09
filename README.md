# Kraken: Guitar Polish From The Deep

A Castle Danger Music Company insert effect (VST3 / AU, built with JUCE). Put it on a guitar track **right after the amp sim**: it polishes the amp's sound for the mix, and **The Oracle** tells you what to change in the amp sim itself.

![Kraken](https://raw.githubusercontent.com/etoney/kraken/screenshots/gui.png)

## The chain (in signal order)
| Stage | What it does |
|---|---|
| **Cleanup** | Low cut (24 dB/oct, 20-300 Hz) and high cut (12 dB/oct, 3-20 kHz), each with its own switch |
| **Resonance** | Dynamic resonance suppressor (STFT, linked L/R). Each frame it compares a fine spectral envelope (1/3 to 1/12 octave, **Sharp**) with a broad 1.5-octave one and ducks only the bumps that stick out, with fast attack and **Speed**-controlled release. **Depth** sets how hard. 100 Hz to 15 kHz |
| **Harshness** | Dynamic bell at 2-6 kHz (**Freq**): cuts pick spikes above the band's own recent level, plus a steady cut when the band sits hotter than the 1 kHz mids. **Amount** sets how much |
| **Sculpt** | Body (180 Hz bell), Mud (400 Hz cut), Bite (2.2 kHz bell), Air (7.5 kHz shelf) |
| **Glue** | Program-relative compressor (threshold rides ~6 dB over the 1.5 s average, ratio up to 4:1, soft knee) with light make-up |
| **In / Out** | Input, Mix, Output, meters, and **Hear Removed** (hear only what Resonance + Harshness remove) |

Latency: 2048 samples at 44.1/48 kHz, 4096 at 88.2/96 kHz, 8192 above (reported to the host). With every stage off Kraken is a clean delay (nulls at -130 dB).

## The Oracle
It measures the raw input (the amp sim's output) and lights eight lamps, each with what it heard and the usual fix in the amp sim:

| Lamp | Measured from |
|---|---|
| **Gain** | Saturation score from the short-term crest factor and the spectral flatness at 1-5 kHz (also shown as a gauge) |
| **Space** | Reverb / delay tails: after each stop, is there a decaying tail still above -45 dB 450 ms later? Plus stereo side-vs-mid energy for wide stereo effects |
| **Lows** | 63 + 125 Hz octave bands vs the 500 Hz-2 kHz mids |
| **Mud** | 250-500 Hz vs 1-2 kHz |
| **Harsh** | 2-4 kHz vs 500 Hz-1 kHz (also flags dull / too dark) |
| **Fizz** | 8-16 kHz vs 2-4 kHz |
| **Level** | Clipping (3+ samples at full scale) and very low level |
| **Noise** | The steady floor left at the end of a stop |

**Auto-Set** listens for 6 s of playing, then sets Low Cut, High Cut, Resonance depth, Harshness amount and frequency (the loudest 1/6-octave band at 2-6 kHz), and Sculpt from the same measurements.

The thresholds were set on simulated amps (`test/guitar_sim.h`: Karplus-Strong riffs through a clipper and cab filter, with switchable reverb, delay, bass, mud, presence, fizz, noise and clipping) and should be checked on real amp-sim renders.

## Building
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Kraken_VST3   # Kraken_AU on macOS
cmake --build build --target kraken_dsp_test && ./build/kraken_dsp_test      # DSP + Oracle checks (no JUCE)
cmake --build build --target KrakenSnapshot                                  # plugin checks + gui.png
```
CI (`.github/workflows/build.yml`) builds universal macOS VST3 + AU and Windows VST3, runs the tests, builds the signed + notarized `.pkg` (when the Apple secrets are set) and the Windows `.exe` installer, test-installs both, and on `main` publishes them to the `downloads-macos` / `downloads-windows` branches. No standalone app.

Castle Danger Music Company. We make music.
