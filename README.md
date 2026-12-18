# Monolizer

[![Build](https://github.com/HelgeSverre/monolizer/actions/workflows/build.yml/badge.svg)](https://github.com/HelgeSverre/monolizer/actions/workflows/build.yml)
![VST3](https://img.shields.io/badge/VST3-supported-success)
![CLAP](https://img.shields.io/badge/CLAP-supported-success)
![LV2](https://img.shields.io/badge/LV2-supported-success)
![Audio Unit](https://img.shields.io/badge/Audio%20Unit-supported-success)
[![Licence MIT](https://img.shields.io/badge/licence-MIT-blue)](LICENSE)

**Make the low end mono while keeping the stereo image above the crossover.**

If a wide bass loses level in mono, listen to the difference between the
channels and choose how much to remove. The editor shows the stereo width
before and after processing.

[Install](#install) · [Quick start](#quick-start) · [Controls](#controls) · [Build](#build) · [References](#references)

[![Monolizer showing the crossover and stereo width by frequency](docs/screenshots/monolizer.png)](docs/screenshots/monolizer.png)

## What it does

- **Mono below a crossover frequency.** You set the frequency, how steep the
  transition is, and how much of the stereo difference is removed.
- **Two filter modes.** Minimum phase has no latency. Linear phase has no
  phase shift and reports its latency to the host.
- **A choice of mono source.** Take the low end from the sum of both
  channels, or from the left or the right channel only.
- **Level and width trims.** A gain for the low part and a width control for
  the part above the crossover frequency.
- **Auto Frequency.** The plugin follows the lowest strong note and puts the
  crossover frequency above it.
- **Live display.** The stereo width of the input and the output in sixteen
  bands, and the correlation of left and right in the low end.
- **A monitor for the removed signal.** Listen to what the plugin takes away.

## Formats and systems

| Format | Bundle |
| --- | --- |
| VST3 | `Monolizer.vst3` |
| CLAP | `Monolizer.clap` |
| LV2 | `Monolizer.lv2` |
| Audio Unit (macOS) | `Monolizer.component` |

Monolizer accepts stereo audio and returns stereo audio. Development and
testing take place on macOS. The build also targets Linux and Windows.

## Install

[Build from source](#build) or download and extract an archive from a successful [Actions run](https://github.com/HelgeSverre/monolizer/actions/workflows/build.yml) while its artifacts are available.

Copy the entire bundle for your format into the matching folder. From a source checkout, `just install` builds and copies the bundles for your user account.

| System | VST3 | CLAP | LV2 | Audio Unit |
| --- | --- | --- | --- | --- |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` | `~/Library/Audio/Plug-Ins/LV2` | `~/Library/Audio/Plug-Ins/Components` |
| Linux | `~/.vst3` | `~/.clap` | `~/.lv2` | — |
| Windows | `%LOCALAPPDATA%\Programs\Common\VST3` | `%LOCALAPPDATA%\Programs\Common\CLAP` | `%APPDATA%\LV2` | — |

Rescan plugins in your DAW and look for **Monolizer** under audio effects.

## Quick start

1. Insert **Monolizer** on a stereo loop with a wide bass. Start with the **Default** program.
2. Set **LISTEN** to **Removed** and sweep **FREQ**. You hear the stereo difference below the crossover. A bass that is already mono produces little or no sound here.
3. Switch **LISTEN** back to **Output**. Reduce **MIX** to restore some of the width and compare the result with bypass.

## Controls

### The three large knobs

| Knob | Range | Default | What it does |
| --- | --- | --- | --- |
| **FREQ** | 20 Hz to 1000 Hz | 120 Hz | The crossover frequency. Below it the signal becomes mono. |
| **KNEE** | 0 to 1 | 0.5 | How wide the transition from mono to stereo is. At 0 it is as steep as possible. At 1 it covers about four octaves. |
| **MIX** | 0 % to 100 % | 100 % | How much of the stereo difference below the crossover frequency is removed. 100 % gives a mono low end. 0 % removes nothing. |

### The options row

| Control | Values | Default | What it does |
| --- | --- | --- | --- |
| **LOW GAIN** | -12 dB to +12 dB | 0 dB | The level of the part below the crossover frequency. A wide low end can lose level when it becomes mono. Use this gain to bring the level back. |
| **AUTO FREQ** | Off, On | Off | The plugin finds the lowest strong band of the input, between 24 Hz and 540 Hz. It puts the crossover frequency one octave above the centre of that band, but not below 40 Hz and not above 500 Hz. While it is on, the FREQ knob shows that frequency and does not set it. |
| **SOURCE** | Sum, Left, Right | Sum | Where the mono low end comes from. **Sum** adds left and right. A low signal that is out of phase between the channels then cancels. **Left** and **Right** use one channel, so nothing cancels, and the low end of the other channel is dropped. |
| **PHASE** | Minimum, Linear | Minimum | **Minimum** has no latency, but the phase of the signal turns around the crossover frequency. **Linear** has no phase shift, and a latency of 96 ms at 48 kHz. A host cannot automate this control, because it changes the latency. |
| **LISTEN** | Output, Removed | Output | **Removed** plays the side signal that the plugin takes away, in place of the result. |
| **HIGH WIDTH** | 0 % to 200 % | 100 % | The stereo width above the crossover frequency. 0 % makes the whole signal mono. |

### The header

| Control | What it does |
| --- | --- |
| **Power button** | Bypass. The host sees it as the bypass control of the plugin. The bypassed signal keeps the phase shift or the delay of the active plugin, so a change does not click and the signal does not move in time. |
| **Program button** | Loads the next program: Default, Kick and Bass, Vinyl Safe, Club Master, Follow the Bass. It shows "Custom" after you change a setting. A host also lists the programs. |
| **Size button** | The size of the editor: 100 %, 150 % or 200 %. The session stores it. |

One more parameter, **Output Gain** (-24 dB to +24 dB), has no control in the
editor. A host shows it in its own parameter list.

### Mouse and keyboard

| Action | Result |
| --- | --- |
| Drag a knob up or down | Changes the value. Hold Shift for a fine change. |
| Double-click a knob | Sets the default value. |
| Double-click the value under a knob | Type a value. Enter accepts it and Escape cancels. `1.2k` is 1200. |
| Scroll on a knob | Changes the value in steps. Hold Shift for smaller steps. |
| Arrow keys | Change the knob that you clicked last. Shift gives steps of 10. |
| Drag in the visualizer | Left and right move the crossover frequency. Up and down set MIX. |
| Scroll in the visualizer | Changes KNEE. |

The marks around a knob show the two ends of its range and its default value.

### The visualizer

The frequency axis runs from 20 Hz at the left to 5 kHz at the right.

| Part | Meaning |
| --- | --- |
| **Cyan body** | What the settings do to the stereo width. Where the body is a thin tube, the output is mono. Where it has its full radius, the width is that of the input. HIGH WIDTH above 100 % makes the body larger. |
| **Bright ring** | The crossover frequency. |
| **White rings** | The measured stereo width of the input. There is one ring for each band that has a signal. |
| **Particles** | The measured stereo width of the output. They fill the radius of that width, and a louder band is brighter. |
| **LOW-END CORRELATION** | How alike left and right are below the crossover frequency, for the input and for the output. +1 is mono. 0 is unrelated. A negative value is red: such a low end loses level on a mono system. |

Without a signal the particles fill the body and stand still. The editor then
does not draw, so it uses almost no processor time.

The measurements need a host that runs the editor in the same process as the
plugin. Most hosts do. In another host the editor works, but it shows no
measurements.

Compare these settings in the editor.
[MIX at 60 %](docs/screenshots/monolizer-partial.png),
[KNEE at 1 with LISTEN set to Removed](docs/screenshots/monolizer-soft-knee.png),
[the options in use](docs/screenshots/monolizer-options.png).

See [all parameters](#parameters-and-automation) and the [factory programs](#presets-and-state).

## How it works

```text
Left and right → mid and side → low and high bands → trim gain and width → stereo
```

**MIX** reduces the low side signal. **LOW GAIN** adjusts the low end and
**HIGH WIDTH** scales the high side signal. **Minimum** adds no latency.
**Linear** preserves phase and adds delay. See the [DSP reference](#dsp) for
the equations and sample counts.

### Repository layout

<details>
<summary>Source files and session compatibility</summary>

| Path | Content |
| --- | --- |
| `dsp/` | The split filter, the linear-phase filter, and the analyzer. Header-only. |
| `plugin/` | The plugin (`MonolizerPlugin.cpp`), the processor (`MonolizerDSP.hpp`), parameters and programs (`Parameters.hpp`), the measurements that the editor reads (`MonolizerShared.hpp`), the editor (`MonolizerUI.cpp`), its layout (`MonolizerUIModel.hpp`), and the visualizer data (`MonolizerUIDisplay.hpp`). |
| `plugin/ui/` | Editor components: drawing, screenshot capture, drag, scroll. |
| `tests/` | One test program for each area. |
| `tools/` | The DPF patches (`patch_dpf.py`), `screenshots.sh`, `display_test.sh`, and the LV2 vocabulary for validation. |
| `assets/ui/runtime/` | The fonts that the plugin contains. |

Parameter IDs and ranges are a contract with host sessions. Do not rename,
reorder, or remove an entry of `ParameterId` in `plugin/Parameters.hpp`. Add
new parameters at the end. The same holds for the programs in `kPrograms`:
hosts store the program number.

| File | Content |
| --- | --- |
| `dsp/width_filter.h` | The minimum-phase split and the response functions. |
| `dsp/linear_phase.h` | The FFT, the FIR design, and the convolver. |
| `dsp/analyzer.h` | The band measurements and the correlation. |
| `plugin/MonolizerDSP.hpp` | The processor. |

</details>

## Build

You need CMake 3.15 or later, Ninja, a C++17 compiler, Python 3, and
[`just`](https://github.com/casey/just). The first configure downloads a
pinned revision of the
[DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF) (DPF).

```sh
just build
just test
```

The bundles go to `output/`. Run `just install` to copy them to the [plugin folders](#install)
or `just ui` to open the standalone editor with a built-in test signal.

The recipes run on macOS, Linux and Windows. On Windows they run in
PowerShell and build with MinGW-w64 (`gcc`, `g++` and `ninja` on the `PATH`,
for example from MSYS2), because DPF does not build with Visual Studio. On
Linux, the editor needs the X11 and OpenGL development packages:
`libx11-dev libxext-dev libxrandr-dev libxcursor-dev libgl1-mesa-dev
libdbus-1-dev` on Debian and Ubuntu.

<details>
<summary>Commands, validation and build options</summary>

| Command | Purpose |
| --- | --- |
| `just build` | Configure and build everything. Copies the plugin bundles to `output/`. |
| `just test` | Build and run all tests. |
| `just warnings` | A strict warning pass (`-Wall -Wextra -Wpedantic -Werror`) over the headers. |
| `just ui` | Open the standalone editor. It plays a built-in test signal. |
| `just screenshots` | macOS and Linux: write the pictures in `docs/screenshots/` again. |
| `just display-test` | macOS: move the editor window between displays with different scales and write a PNG after each move. |
| `just install` | Copy the bundles from `output/` to the plugin folders of the current user (see [Install](#install)). |
| `just validate` | macOS and Linux: validate the LV2 bundle. On macOS, also install the plugin and run `auval`. |
| `just validate-hosts` | macOS and Linux: run `pluginval` at strictness 10 on the VST3 and the Audio Unit, and `clap-validator` on the CLAP bundle. |
| `just sign "<identity>"` | macOS: sign the bundles in `output/` with a Developer ID identity and the hardened runtime. |
| `just notarize <profile>` | macOS: send the signed bundles to the Apple notary service and staple the tickets. Create the profile once with `xcrun notarytool store-credentials <profile>`. |
| `just clean` | Delete `build/` and `output/`. |

The environment variables `MONOLIZER_BUILD_DIR`, `MONOLIZER_OUTPUT_DIR`, and
`MONOLIZER_BUILD_TYPE` change the defaults. `MONOLIZER_CMAKE_FLAGS` adds
CMake arguments to the configure step, for example
`-DMONOLIZER_BUILD_STANDALONE=OFF` on a machine without an audio backend.

</details>

## References

[Parameters and automation](#parameters-and-automation) · [MIDI](#midi) · [Presets and state](#presets-and-state) · [DSP](#dsp) · [Sources](#sources)

### Parameters and automation

The host calls **MIX** *Mono* and **LISTEN** *Monitor*. The host can automate
all parameters except Monitor and Phase. The parameter ID is the zero-based
index. The key is the parameter symbol.

<details>
<summary>All 11 parameters</summary>

| ID | Parameter | Key | Range or values | Default | Automation |
| ---: | --- | --- | --- | --- | --- |
| 0 | Frequency | `frequency` | 20 to 1,000 Hz | 120 Hz | Yes |
| 1 | Knee | `knee` | 0 to 1 | 0.5 | Yes |
| 2 | Mono | `mono` | 0 to 100% | 100% | Yes |
| 3 | Monitor | `monitor` | Output, Removed | Output | No |
| 4 | Output Gain | `gain` | −24 to +24 dB | 0 dB | Yes |
| 5 | Bypass | `dpf_bypass` | Off, On | Off | Yes |
| 6 | Source | `source` | Sum, Left, Right | Sum | Yes |
| 7 | Low Gain | `low_gain` | −12 to +12 dB | 0 dB | Yes |
| 8 | High Width | `high_width` | 0 to 200% | 100% | Yes |
| 9 | Auto Frequency | `auto_frequency` | Off, On | Off | Yes |
| 10 | Phase | `phase` | Minimum, Linear | Minimum | No |

</details>

### MIDI

Monolizer has no MIDI input or output. Use host automation for parameter changes.

### Presets and state

The program button cycles through the factory bank. Loading a program leaves
bypass unchanged. The host stores the editor size with the session.

| Program | Frequency | Knee | Phase |
| --- | --- | --- | --- |
| Default | 120 Hz | 0.5 | Minimum |
| Kick and Bass | 100 Hz | 0.3 | Minimum |
| Vinyl Safe | 300 Hz | 0.6 | Minimum |
| Club Master | 150 Hz | 0.15 | Linear |
| Follow the Bass | Auto, starting at 120 Hz | 0.4 | Minimum |

### DSP

The plugin converts left and right to mid, `(L + R) / 2`, and side,
`(L - R) / 2`. It splits each into a low part and a high part and builds the
output from the parts.

```
mid  = mid high + Low Gain * (mid low + source * Mono * side low)
side = High Width * side high + Low Gain * (1 - Mono) * side low
```

`source` is 0 for Sum, +1 for Left and -1 for Right. Mono is the MIX knob.

<details>
<summary>Filter modes, knee, latency and measurements</summary>

#### Minimum phase

The split is a chain of four filter stages. Each stage has a corner
frequency. It splits its input into a low band and a high band that add up to
a first-order allpass filter.

- The high part is in phase with the whole signal at every frequency. Its
  share rises smoothly from 0 to 1 and has no peak.
- The share is 50 % at the crossover frequency.
- With MIX at 0 % the plugin is an allpass filter. It changes no level, but
  the output is not identical to the input.

#### Linear phase

The low part comes from a symmetric FIR filter with the same frequency
response.

| Sample rate | Filter length | Latency |
| --- | --- | --- |
| 44.1 kHz, 48 kHz | 8192 samples | 4608 samples |
| 88.2 kHz, 96 kHz | 16384 samples | 9216 samples |
| 176.4 kHz, 192 kHz | 32768 samples | 18432 samples |

- With MIX at 0 % and LOW GAIN and HIGH WIDTH at their defaults, the output
  is the delayed input, bit for bit.
- The filter is replaced at most once for each block of 1/16 of its length.
  A fast change of the crossover frequency can make a faint step in this
  mode.

#### Knee

KNEE sets the distance between the four corner frequencies. At 0 they are
equal, and the share of the high part falls by 48 dB per octave far below the
crossover frequency. At 1 they cover four octaves.

#### Measurements

Sixteen bandpass filters, each half an octave wide, measure the mid and side
signals of the input and the output. They run only while an editor is open or
AUTO FREQ is on.

</details>

### Sources

| Source | What it documents |
| --- | --- |
| [Parameters and factory programs](plugin/Parameters.hpp) | Names, symbols, ranges, automation flags and initial values. |
| [Minimum-phase split](dsp/width_filter.h) and [linear-phase filter](dsp/linear_phase.h) | Crossover response, frequency spread and convolution. |
| [Analyzer](dsp/analyzer.h) | Band widths and low-end correlation. |
| [Processor](plugin/MonolizerDSP.hpp) | Signal routing and automatic frequency selection. |

## Licence and credits

[MIT](LICENSE).

The plugin contains the Inter font, which has the SIL Open Font License (see
[font licence](assets/ui/ui-font-OFL.txt)). It is built with DPF, which has the ISC
licence.
