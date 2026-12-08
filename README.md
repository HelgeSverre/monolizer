# Monolizer

**Makes the low end of a stereo signal mono.**

Monolizer splits the signal at a crossover frequency. Below that frequency it
reduces the difference between left and right, by an amount that you set.
Above it the stereo image stays as it was. The editor shows the stereo width
of the input and of the output while the signal plays.

It builds as VST3, CLAP, LV2, and Audio Unit with the
[DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF).

![Monolizer editor](docs/screenshots/monolizer.png)

## Controls

Three large knobs:

| Knob | Parameter | Range | Default | Function |
| --- | --- | --- | --- | --- |
| FREQ | Frequency | 20 Hz to 1000 Hz | 120 Hz | The crossover frequency. |
| KNEE | Knee | 0 to 1 | 0.5 | The width of the transition from mono to stereo. 0 is the steepest transition. 1 spreads it over about four octaves. |
| MIX | Mono | 0 % to 100 % | 100 % | How much of the stereo difference below the crossover frequency is removed. 100 % gives a mono low end. 0 % changes no level. |

The options row below them:

| Control | Parameter | Range | Default | Function |
| --- | --- | --- | --- | --- |
| LOW GAIN | Low Gain | -12 dB to +12 dB | 0 dB | The level of the part below the crossover frequency. A low end that was wide can lose level when it becomes mono. This gain restores it. |
| AUTO FREQ | Auto Frequency | Off, On | Off | The plugin finds the lowest strong band of the input, between 24 Hz and 540 Hz, and puts the crossover frequency one octave above its centre, limited to 40 Hz to 500 Hz. The FREQ knob then shows that frequency and does not set it. |
| SOURCE | Source | Sum, Left, Right | Sum | Where the mono low end comes from. Sum adds left and right: a low signal that is out of phase between the channels cancels. Left and Right take one channel, so nothing cancels. |
| PHASE | Phase | Minimum, Linear | Minimum | Minimum has no latency and turns the phase around the crossover frequency. Linear has no phase shift and a latency of 96 ms at 48 kHz, which the plugin reports to the host. A host cannot automate Phase. |
| LISTEN | Monitor | Output, Removed | Output | Removed plays the side signal that the plugin takes away. |
| HIGH WIDTH | High Width | 0 % to 200 % | 100 % | The stereo width above the crossover frequency. |

The header:

| Control | Function |
| --- | --- |
| Power button | Bypass. The host sees it as the bypass parameter of the plugin. A bypassed plugin keeps the phase shift or the delay of the active one, so the change does not click and the signal does not move in time. |
| Program button | Loads the next program: Default, Kick and Bass, Vinyl Safe, Club Master, Follow the Bass. It shows Custom after a change. A host also lists the programs. |
| Size button | The editor size: 100 %, 150 %, 200 %. The session stores it. |

Output Gain, -24 dB to +24 dB, has no control in the editor. A host shows it
in its own parameter list.

### Visualizer

The frequency axis runs from 20 Hz at the left to 5 kHz at the right.

| Part | Meaning |
| --- | --- |
| Cyan body | What the settings do to the stereo width. A thin tube is mono. The full radius is the width of the input. High Width above 100 % makes the body larger. |
| Bright ring | The crossover frequency. |
| White rings | The measured stereo width of the input, one ring for each half-octave band that has a signal. |
| Particles | The measured stereo width of the output. They fill the radius of that width, and a louder band is brighter. |
| LOW-END CORRELATION | The correlation of left and right below the crossover frequency, for the input and the output. +1 is mono. 0 is unrelated. A negative value is red: that low end loses level on a mono system. |

The measurements need a host that runs the editor in the process of the
plugin, which most hosts do. Without a signal the particles fill the body and
stand still, and the editor does not draw.

| Action | Result |
| --- | --- |
| Drag a knob up or down | Changes the value. Hold Shift for a fine change. |
| Double-click a knob | Sets the default value. |
| Double-click the value under a knob | Type a value. Enter accepts it, Escape cancels. `1.2k` is 1200. |
| Scroll on a knob | Changes the value by steps. Hold Shift for smaller steps. |
| Arrow keys | Change the knob that was clicked last. Shift gives steps of 10. |
| Drag in the visualizer | Left and right move the crossover frequency. Up and down set MIX. |
| Scroll in the visualizer | Changes KNEE. |

The marks around a knob are the two ends of its range and its default value.

More editor states: [MIX at 60 %](docs/screenshots/monolizer-partial.png),
[KNEE at 1 with LISTEN set to Removed](docs/screenshots/monolizer-soft-knee.png),
[the options in use](docs/screenshots/monolizer-options.png).

## How it works

The input is converted to mid, `(L + R) / 2`, and side, `(L - R) / 2`. Each
is split into a low part and a high part. The output is:

```
mid  = mid high + Low Gain * (mid low + source * Mono * side low)
side = High Width * side high + Low Gain * (1 - Mono) * side low
```

`source` is 0 for Sum, +1 for Left and -1 for Right.

**Minimum phase.** The split is a chain of four filter stages. Each stage has
a corner frequency and splits its input into a low band and a high band that
sum to a first-order allpass. The high part of the chain is in phase with the
allpassed signal at every frequency, and its share rises smoothly from 0 to
1 without a peak. With Mono at 0 % the plugin is an allpass: it changes no
level, but the output is not bit-identical to the input.

**Linear phase.** The low part comes from a symmetric FIR filter with the
same magnitude response: 8192 taps at 44.1 kHz and 48 kHz, 16384 at 88.2 kHz
and 96 kHz, 32768 above. A partitioned convolver applies it in the frequency
domain. The latency is 9/16 of the filter length. With Mono at 0 % and the
other controls at their defaults, the output is the delayed input, bit for
bit. A fast change of the crossover frequency in this mode can make a faint
step, because the filter is replaced once for each block of 1/16 of its
length.

The share of the high part is 50 % at the crossover frequency. Knee sets the
distance between the four corner frequencies. At 0 they are equal: the share
falls by 48 dB per octave far below the crossover frequency. At 1 they cover
four octaves.

The measurements use sixteen half-octave bandpass filters on the mid and
side signals of the input and the output. They run only while an editor is
open or Auto Frequency is on.

| File | Content |
| --- | --- |
| `dsp/width_filter.h` | The minimum-phase split and the response functions. |
| `dsp/linear_phase.h` | The FFT, the FIR design, and the convolver. |
| `dsp/analyzer.h` | The band measurements and the correlation. |
| `plugin/MonolizerDSP.hpp` | The processor. |

## Build

Requirements: CMake 3.15 or later, Ninja, a C++17 compiler, Python 3, and
[`just`](https://github.com/casey/just). The first configure downloads the
pinned DPF revision.

| Command | Purpose |
| --- | --- |
| `just build` | Configure and build everything. Copies the plugin bundles to `output/`. |
| `just test` | Build and run all tests. |
| `just warnings` | Strict warning pass (`-Wall -Wextra -Wpedantic -Werror`) over the headers. |
| `just ui` | Open the standalone editor with a built-in test signal. |
| `just screenshots` | Regenerate `docs/screenshots/`. |
| `just display-test` | macOS: move the editor window between displays with different scales and write a PNG after each move. |
| `just install` | Copy the bundles from `output/` to the macOS plugin folders of the current user. |
| `just validate` | Validate the LV2 bundle. On macOS, also install the plugin and run `auval`. |
| `just validate-hosts` | Run `pluginval` at strictness 10 on the VST3 and the Audio Unit, and `clap-validator` on the CLAP bundle. |
| `just sign "<identity>"` | Sign the macOS bundles in `output/` with a Developer ID identity and the hardened runtime. |
| `just notarize <profile>` | Send the signed bundles to the Apple notary service and staple the tickets. Create the profile once with `xcrun notarytool store-credentials <profile>`. |
| `just clean` | Delete `build/` and `output/`. |

`MONOLIZER_BUILD_DIR`, `MONOLIZER_OUTPUT_DIR`, and `MONOLIZER_BUILD_TYPE`
change the defaults.

## Layout

| Path | Content |
| --- | --- |
| `dsp/` | The split filter, the linear-phase filter, and the analyzer. Header-only. |
| `plugin/` | The plugin: `MonolizerPlugin.cpp`, `MonolizerDSP.hpp`, `Parameters.hpp` (parameters and programs), `MonolizerShared.hpp` (the measurements that the editor reads), the editor (`MonolizerUI.cpp`), its layout model (`MonolizerUIModel.hpp`), and the visualizer data (`MonolizerUIDisplay.hpp`). |
| `plugin/ui/` | Editor components: drawing, screenshot capture, drag, scroll. |
| `tests/` | One test program per area. |
| `tools/` | The DPF patches (`patch_dpf.py`), `screenshots.sh`, and the LV2 vocabulary for validation. |
| `assets/ui/runtime/` | The fonts embedded in the plugin. |

Parameter IDs and ranges are a contract with host sessions. Do not rename,
reorder, or remove an entry of `ParameterId` in `plugin/Parameters.hpp`. Add
new parameters at the end. The same holds for the programs in `kPrograms`:
hosts store the program number.

## Licence

GPL-3.0-or-later. The font in `assets/ui/runtime/` is Inter, which has the SIL Open
Font License; see `assets/ui/ui-font-OFL.txt`.
