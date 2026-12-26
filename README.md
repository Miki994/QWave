# QWave — Modern DVB-T2 TV Player & RTL-SDR FM Radio

**QWave** is a lightweight, native Linux desktop application built in **C++23** and **Qt6** for watching Digital Terrestrial Television (**DVB-T2**) and listening to **FM / RDS Radio** using USB DVB-T2 / RTL-SDR tuners (such as Astrometa / Panasonic MN88473 + R828D / RTL2832U).

> **AI-Assisted Development Notice:**  
> This entire project—including its C++23/Qt6 architecture, Linux DVBv5 API integration, libmpv rendering pipeline, RTL-SDR FM engine, bilingual UI system, and portable AppImage packaging—was designed, written, and optimized entirely with the assistance of **Google Gemini AI**.

---

## Key Features

### 1. DVB-T2 Television & UHF Radio
* **Direct Linux DVBv5 API Integration:** Fast hardware tuning via `libdvbv5` (`dvb-fe` / `dvb-demux`) without external `dvbv5-zap` process overhead.
* **High-Performance Video Engine (`libmpv`):** Hardware-friendly, low-memory (`~140–170 MB` RAM during 1080p50 HEVC playback) rendering with 4 MB kernel DVR ring-buffering, PAT/PMT/PCR filtering, and error concealment.
* **Live Signal Telemetry:** Real-time **Signal Strength (%)** and **SNR (dB)** progress indicators with hot-plug USB disconnect protection.
* **Channel Grouping & EPG:** Automatic grouping by MUX frequency and provider, scrambled channel detection (`🔒`), UHF Radio support (`📻`), Electronic Program Guide (**EPG**), and one-click Transport Stream recording (`.ts`).
* **Cinema Fullscreen Mode:** Distraction-free fullscreen playback (`F`, `F11`, or `Esc` to exit).

### 2. European DVB-T2 MUX Database & Deep Lock Scanner
* **Built-in European Frequency Database (`eu_dvbt2_muxes.json`):** Preloaded regional MUX presets across European countries.
* **Deep Lock Scanning:** Two-stage scanning using `dvbv5-scan` (`-T 6` with automatic `-T 9` deep-lock fallback) to reliably detect weak or distant multiplexes.

### 3. RTL-SDR FM Radio & Spectrum Scanner
* **High-Fidelity FM Demodulation:** Powered by `rtl_fm` (`-s 200k -r 48k -F 9 -A fast -E deemp`) piped directly into `mpv`.
* **Interactive Spectrum & Station Management:** Fast band scanning via `rtl_power`, station presets saved in JSON, and automatic tuner handoff between DVB-T2 and RTL-SDR modes.

### 4. Bilingual Interface & Portable Packaging
* **Instant Language Switching (`Srpski / English`):** Live UI translation across the main player, channel list, settings, and dialogs via `Lang.h`.
* **XDG-Compliant User Storage:** All user configurations, scanned TV channels, FM presets, and language preferences are stored in `~/.config/QWave/` (`channels.json`, `channels.conf`, `fm_stations.json`, `qwave_settings.json`), allowing seamless execution from a read-only **AppImage**.

---

## Tech Stack & Dependencies

* **Language & Standard:** C++23
* **GUI Framework:** Qt6 (`Widgets`, `Svg`, `Core`, `Gui`)
* **Media & Codecs:** `libmpv`, `FFmpeg` (`libavcodec`, `libavformat`, `libswscale`)
* **DVB & SDR Backend:** `libdvbv5` (`v4l-utils`), `rtl-sdr` (`rtl_fm`, `rtl_power`), `ALSA` / `PipeWire`
* **Build System:** CMake

---

## Project Structure

```text
Qwave/
├── CMakeLists.txt          # CMake build configuration
├── main.cpp                # Application entry point
├── Lang.h                  # Bilingual translation engine (Serbian / English)
├── MainWindow.h / .cpp     # Main player window, channel dock, OSD & lazy dialog loader
├── MpvWidget.h / .cpp      # libdvbv5 tuner controller & libmpv video/audio renderer
├── ChannelModel.h / .cpp   # Channel data structures & ~/.config/QWave persistence
├── SettingsDialog.h / .cpp # Adapter selection, EU MUX scanner & language settings
├── EpgDialog.h / .cpp      # Electronic Program Guide viewer
├── FmWindow.h / .cpp       # RTL-SDR FM radio player & spectrum scanner
├── eu_dvbt2_muxes.json     # European DVB-T2 country & multiplex frequency database
└── qwave.svg               # Vector application icon
```

---

## Building from Source (Fedora / Linux)

### 1. Install Build & Runtime Dependencies (Fedora)
```bash
sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel \
  mpv-libs-devel libdvbv5-devel v4l-utils rtl-sdr mpv
```

### 2. Compile the Application
```bash
cd ~/Qwave
mkdir -p build && cd build
cmake ..
make -j\$(nproc)
./qwave
```

---

## Portable AppImage Packaging

QWave includes a standalone `AppDir` build pipeline using `appimagetool` that bundles Qt6, `libmpv`, `libdvbv5`, `FFmpeg`, CLI utilities (`dvbv5-scan`, `rtl_fm`, `rtl_power`), and `eu_dvbt2_muxes.json` into a single portable **`QWave-x86_64.AppImage`** executable:

```bash
chmod +x QWave-x86_64.AppImage
./QWave-x86_64.AppImage
```

*(Note: On a fresh Linux system, ensure the `rtl-sdr` udev rules are installed if using RTL-SDR FM mode as a non-root user.)*

---

## Author & Credits

* **Author:** Miroslav Loner
* **Development & Optimization:** Built entirely with **Google Gemini AI**
