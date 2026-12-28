<div align="center">

# QWave

**DVB-T2 television, FM and DAB+ radio for the Linux desktop**

C++23 · Qt 6 · libmpv · libdvbv5

</div>

---

> [!IMPORTANT]
> **AI-assisted project.** QWave's code was written with AI. **Claude by Anthropic** was used to
> review, rewrite and extend the application: tuning and scanning, video output, the FM
> demodulator and RDS decoder, DAB+, the programme guide, the interface, translations and this
> document. An earlier prototype was generated with Google Gemini.

## Contents

[Features](#features) · [Hardware](#hardware) · [Install](#install) · [Build](#build) ·
[First run](#first-run) · [Usage](#usage) · [Files](#files) · [Troubleshooting](#troubleshooting) ·
[Project layout](#project-layout) · [Third-party software](#third-party-software) · [License](#license)

## Features

**Television (DVB-T / T2)**
- Direct tuning through `libdvbv5`, with GPU decoding (VA-API or NVDEC) and OpenGL output
- Channel scan by country and multiplex, or a blind UHF / VHF scan
- Channel list grouped by multiplex and provider
- Scrambled channels are detected from the broadcast and marked with a lock
- Programme guide (EPG) with Serbian Latin, Cyrillic and other DVB character sets
- Recording to `.ts`, signal and SNR meters, fullscreen mode

**FM radio (RTL-SDR)**
- Built-in demodulator with stereo, RDS station name and radio text
- Quick and deep band scans that reject noise and weak stations
- Signal level in estimated dBm and S-units

**DAB+ radio (RTL-SDR)**
- Band III scan, ensemble and station list, scrolling text
- Uses `welle-cli`, whose web server QWave restricts to `127.0.0.1`

**Interface**
- Srpski, English, Deutsch, Español, Magyar, Français, Italiano, Nederlands, Dansk
- HiDPI-aware dark theme

## Hardware

| Purpose | Needed | Tested by the project |
|---|---|---|
| Television | A DVB-T2 adapter supported by the Linux kernel | Astrometa T2hybrid (cx231xx, MN88473, R828D) |
| FM and DAB+ | An RTL-SDR (RTL2832U) stick | RTL-SDR with R820T tuner |

The cx231xx Astrometa model cannot be used as an SDR, so FM and DAB+ need the separate RTL-SDR stick.

## Install

### Fedora

Build tools and libraries:

```bash
sudo dnf install cmake gcc-c++ pkgconf-pkg-config \
  qt6-qtbase-devel qt6-qtsvg mpv-devel libdvbv5-devel
```

Programs used while running:

```bash
sudo dnf install v4l-utils rtl-sdr mpv
```

DAB+ needs `welle-cli`, from [RPM Fusion](https://rpmfusion.org/Configuration):

```bash
sudo dnf install welle-io
```

### Debian / Ubuntu (not tested)

```bash
sudo apt install cmake g++ pkg-config qt6-base-dev libqt6opengl6-dev libqt6svg6 \
  libmpv-dev libdvbv5-dev dvb-tools rtl-sdr mpv welle.io
```

Qt **6.2 or newer** is required; 6.5 or newer is recommended for zero-copy VA-API.

## Build

```bash
git clone https://github.com/Miki994/qwave.git
cd qwave
cmake -B build
cmake --build build -j
./build/qwave
```

The build type defaults to `Release`. Keep `libqwave_loopback.so` in the same folder as the
`qwave` program; DAB+ does not start without it.

## First run

1. **Access to devices.** If the tuner cannot be opened, add yourself to the `video` group,
   then log out and in:
   ```bash
   sudo usermod -aG video "$USER"
   ```
2. **Firmware.** Some demodulators need firmware from `linux-firmware`. Check the kernel log:
   ```bash
   sudo dmesg | grep -i -E "dvb|firmware"
   ```
3. **RTL-SDR.** Stop the kernel from claiming the stick as a TV tuner, then reboot:
   ```bash
   echo "blacklist dvb_usb_rtl28xxu" | sudo tee /etc/modprobe.d/blacklist-rtlsdr.conf
   ```
   Skip this if you also use that stick to watch television.
4. **Scan.** Open *Settings*, choose the tuner, country and multiplex, and start the scan.

## Usage

| Action | How |
|---|---|
| Play a channel | Click it, or select it and press Enter |
| Show or hide the channel list | *Channels* button |
| Fullscreen | `F` or `F11`; `Esc` leaves |
| Programme guide | *EPG* while a channel is playing |
| Record | *Record*; files are saved to your Videos folder |
| Change language | *Settings* → *Interface Language* |

FM and DAB+ share one stick, so opening one closes the other.

**Your own multiplex list:** copy `resources/eu_dvbt2_muxes.json` to `~/.config/QWave/`, edit
it, and press *Reload JSON*.

## Files

Everything is stored in `~/.config/QWave/`:

| File | Contents |
|---|---|
| `channels.json`, `channels.conf` | TV and radio channels from scans |
| `fm_stations.json` | FM stations |
| `dab_stations.json` | DAB+ stations |
| `qwave_settings.json` | Language |
| `QWave.conf` | Tuner and guide settings |

## Troubleshooting

| Problem | Try |
|---|---|
| Picture breaks up | Check antenna and cables; SNR matters more than signal strength |
| No GPU decoding | Run `vainfo` and check your codec (H.264 / HEVC) is listed |
| Weak multiplex not found | Scan that multiplex alone; use a short USB extension cable |
| Guide is empty | The broadcaster may send none; wait 15 seconds, then *Refresh* |
| Wrong letters in the guide | Choose another *Encoding* in the guide window |
| `usb_claim_interface` error | Blacklist the kernel driver (see *First run*) |
| DAB+ finds nothing | Confirm your area has DAB+; try another block |

## Project layout

```text
qwave/
├── CMakeLists.txt
├── README.md
├── resources/            multiplex list, icon
└── src/
    ├── main.cpp
    ├── MainWindow        player window and channel list
    ├── MpvWidget         tuner control and video output
    ├── SettingsDialog    tuner, language, channel scan
    ├── ChannelModel      channel storage
    ├── EpgDialog         programme guide
    ├── DvbCharset        DVB text decoding
    ├── FmWindow, FmDsp, RdsDecoder
    ├── DabWindow, loopback.cpp
    ├── AboutDialog
    └── Lang.h, Translations
```

Translations live in `src/Translations.cpp`, keyed by the English text. They were produced by AI
and corrections from native speakers are welcome.

## Third-party software

| Project | Used for | License |
|---|---|---|
| [Qt 6](https://www.qt.io/licensing) | Interface | LGPL-3.0 or GPL, or commercial |
| [mpv / libmpv](https://github.com/mpv-player/mpv) | Playback | GPL-2.0-or-later (LGPL builds: LGPL-2.1-or-later) |
| [FFmpeg](https://ffmpeg.org/legal.html) | Decoding, via mpv | LGPL-2.1-or-later, GPL with GPL parts |
| [v4l-utils](https://git.linuxtv.org/v4l-utils.git) | `libdvbv5`, `dvbv5-scan` | LGPL-2.1 / GPL-2.0 |
| [rtl-sdr](https://osmocom.org/projects/rtl-sdr/wiki) | `rtl_sdr`, `rtl_power` | GPL-2.0-or-later |
| [welle.io](https://github.com/AlbrechtL/welle.io) | `welle-cli` | GPL-2.0-or-later |

## License

A license for QWave has not been chosen yet. Until one is added, no permission to copy or
redistribute the code is granted.
