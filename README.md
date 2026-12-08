# Monolizer

[![build](https://github.com/HelgeSverre/monolizer/actions/workflows/build.yml/badge.svg)](https://github.com/HelgeSverre/monolizer/actions/workflows/build.yml)
![version 0.4.0](https://img.shields.io/badge/version-0.4.0-informational)
![VST3](https://img.shields.io/badge/VST3-supported-success)
![CLAP](https://img.shields.io/badge/CLAP-supported-success)
![LV2](https://img.shields.io/badge/LV2-supported-success)
![Audio Unit](https://img.shields.io/badge/Audio%20Unit-supported-success)
[![licence MIT](https://img.shields.io/badge/licence-MIT-blue)](LICENSE)

**Makes the low end of a stereo signal mono.**

A bass that is different in the left and right channel loses level on a mono
system, and it causes problems when a record is cut to vinyl. Monolizer removes that difference
below a frequency that you choose. Above that frequency the stereo image
stays as it was. The editor shows the stereo width of the input and of the
output while the signal plays.

![The Monolizer editor](docs/screenshots/monolizer.png)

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

The plugin has two inputs and two outputs. It is developed and tested on
macOS. The build also has Linux and Windows targets.

There is no installer yet. Build the plugin from source: see [Build](#build).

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

## The visualizer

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

More pictures:
[MIX at 60 %](docs/screenshots/monolizer-partial.png),
[KNEE at 1 with LISTEN set to Removed](docs/screenshots/monolizer-soft-knee.png),
[the options in use](docs/screenshots/monolizer-options.png).

## How it works

The plugin converts left and right to mid, `(L + R) / 2`, and side,
`(L - R) / 2`. It splits each into a low part and a high part and builds the
output from the parts:

```
mid  = mid high + Low Gain * (mid low + source * Mono * side low)
side = High Width * side high + Low Gain * (1 - Mono) * side low
```

`source` is 0 for Sum, +1 for Left and -1 for Right. Mono is the MIX knob.

### Minimum phase

The split is a chain of four filter stages. Each stage has a corner
frequency. It splits its input into a low band and a high band that add up to
a first-order allpass filter.

- The high part is in phase with the whole signal at every frequency. Its
  share rises smoothly from 0 to 1 and has no peak.
- The share is 50 % at the crossover frequency.
- With MIX at 0 % the plugin is an allpass filter. It changes no level, but
  the output is not identical to the input.

### Linear phase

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

### Knee

KNEE sets the distance between the four corner frequencies. At 0 they are
equal, and the share of the high part falls by 48 dB per octave far below the
crossover frequency. At 1 they cover four octaves.

### Measurements

Sixteen bandpass filters, each half an octave wide, measure the mid and side
signals of the input and the output. They run only while an editor is open or
AUTO FREQ is on.

### Source files

| File | Content |
| --- | --- |
| `dsp/width_filter.h` | The minimum-phase split and the response functions. |
| `dsp/linear_phase.h` | The FFT, the FIR design, and the convolver. |
| `dsp/analyzer.h` | The band measurements and the correlation. |
| `plugin/MonolizerDSP.hpp` | The processor. |

## Build

You need CMake 3.15 or later, Ninja, a C++17 compiler, Python 3, and
[`just`](https://github.com/casey/just). The first configure downloads a
pinned revision of the
[DISTRHO Plugin Framework](https://github.com/DISTRHO/DPF) (DPF).

```
just build      # the bundles go to output/
just install    # copy them to the plugin folders of the current user
```

The recipes run on macOS, Linux and Windows. On Windows they run in
PowerShell and build with MinGW-w64 (`gcc`, `g++` and `ninja` on the `PATH`,
for example from MSYS2), because DPF does not build with Visual Studio. On
Linux, the editor needs the X11 and OpenGL development packages:
`libx11-dev libxext-dev libxrandr-dev libxcursor-dev libgl1-mesa-dev
libdbus-1-dev` on Debian and Ubuntu.

| Command | Purpose |
| --- | --- |
| `just build` | Configure and build everything. Copies the plugin bundles to `output/`. |
| `just test` | Build and run all tests. |
| `just warnings` | A strict warning pass (`-Wall -Wextra -Wpedantic -Werror`) over the headers. |
| `just ui` | Open the standalone editor. It plays a built-in test signal. |
| `just screenshots` | macOS and Linux: write the pictures in `docs/screenshots/` again. |
| `just display-test` | macOS: move the editor window between displays with different scales and write a PNG after each move. |
| `just install` | Copy the bundles from `output/` to the plugin folders of the current user (table below). |
| `just validate` | macOS and Linux: validate the LV2 bundle. On macOS, also install the plugin and run `auval`. |
| `just validate-hosts` | macOS and Linux: run `pluginval` at strictness 10 on the VST3 and the Audio Unit, and `clap-validator` on the CLAP bundle. |
| `just sign "<identity>"` | macOS: sign the bundles in `output/` with a Developer ID identity and the hardened runtime. |
| `just notarize <profile>` | macOS: send the signed bundles to the Apple notary service and staple the tickets. Create the profile once with `xcrun notarytool store-credentials <profile>`. |
| `just clean` | Delete `build/` and `output/`. |

`just --list` shows only the recipes for the system it runs on.

`just install` needs no administrator rights. It copies to these folders:

| System | VST3 | CLAP | LV2 | Audio Unit |
| --- | --- | --- | --- | --- |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` | `~/Library/Audio/Plug-Ins/LV2` | `~/Library/Audio/Plug-Ins/Components` |
| Linux | `~/.vst3` | `~/.clap` | `~/.lv2` | |
| Windows | `%LOCALAPPDATA%\Programs\Common\VST3` | `%LOCALAPPDATA%\Programs\Common\CLAP` | `%APPDATA%\LV2` | |

The environment variables `MONOLIZER_BUILD_DIR`, `MONOLIZER_OUTPUT_DIR`, and
`MONOLIZER_BUILD_TYPE` change the defaults. `MONOLIZER_CMAKE_FLAGS` adds
CMake arguments to the configure step, for example
`-DMONOLIZER_BUILD_STANDALONE=OFF` on a machine without an audio backend.

## Layout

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

## Licence

[MIT](LICENSE).

The plugin contains the Inter font, which has the SIL Open Font License (see
`assets/ui/ui-font-OFL.txt`). It is built with DPF, which has the ISC
licence.
