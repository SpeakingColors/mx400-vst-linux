# MX400 VST for Linux 🐈

<p align="center"><a href="https://ko-fi.com/studio87"><img src="https://raw.githubusercontent.com/SpeakingColors/.github/main/assets/kofi-banner.svg" alt="Support Studio 87 on Ko-fi" width="440"></a></p>

<img src="assets/icon.svg" width="96" align="right" alt="icon">

Free, open source MIDI controller plugin (VST3, CLAP and standalone) for the Lexicon MX400 hardware effects unit. Connected by USB it works both ways: it reads programs and names, loads effects, stores and renames programs, and makes and restores full backups. It does not process audio.

<p align="center"><img src="docs/screenshot.png" width="760" alt="MX400 Controller"></p>

## Status
Version 0.2. Checked against a simulated unit and a simulated audio interface (349 map, 269 SysEx, 1464 value and audio, 105 plugin checks), on a real MX400 reading, backup and store work, the rest is **not yet confirmed there**.
- **Real values, both ways:** knobs show ms, seconds, Hz, dB, BPM and note values. Turn a knob here and the unit follows; turn one on the unit and the plugin follows. Double click a value to type one.
- **Use it like a plugin:** Direct I/O (beta) sends a return track to the MX400 through your audio interface and brings it back. Find my MX400 looks for the right pair, Ping latency measures the round trip and tells the DAW.
- **Programs:** all names, search, favourites, load, store, rename, delete, and single programs from files, for program A and B. Changes need a backup first, keep a copy of the old program, and are read back and checked.
- **Backup and restore:** the whole unit into one file. A restore always makes a fresh backup first.
- **Return ducker** in time with the DAW, and **surround to stereo depth**.
- **Your setup is remembered:** ports, channels and wiring are chosen once. Each project keeps its own too. Recall on load puts a project's sound back on the unit.
- **One way over a 5-pin cable:** the MX400 has no MIDI OUT, so there the plugin can only send (CC and program change), and the unit rounds the values.

## Download
See [Releases](../../releases). One zip per release: Windows and macOS installers, Linux Flatpak and .vst3, PDF manual.

## Install notes
- **Windows:** the installer is not signed yet, so SmartScreen may show "Windows protected your PC": click More info, then Run anyway. See the [code signing notes](docs/code-signing-policy.md).
- **macOS:** not signed or notarized by Apple (their program costs money; this project is free). macOS warns the first time; the easy fix is in [macOS install](docs/macos-install.md).
- **Linux:** Flatpak extension for Flatpak DAWs, or copy the .vst3 to `~/.vst3` (CLAP: `~/.clap`). Details in INSTALL.txt inside the zip.

## Build
`cmake -S . -B build && cmake --build build` (needs a C++17 compiler; JUCE and cat-ui are fetched by CMake). Protocol tests without JUCE: `sh tests/run.sh`.

<p align="center">
  <a href="https://ko-fi.com/studio87"><img src="https://img.shields.io/badge/Support_Studio_87-on_Ko--fi-FF5E5B?style=for-the-badge&logo=kofi&logoColor=white" alt="Support Studio 87 on Ko-fi"></a>
</p>

☕ Free and open source, made by one person. If it helps your music, a coffee on [Ko-fi](https://ko-fi.com/studio87) keeps it coming. 💜

## Docs
- [MIDI implementation](docs/MIDI-IMPLEMENTATION.md)
- [First test on a real unit](docs/CAPTURE-GUIDE.md)
- [macOS install](docs/macos-install.md)
- [Code signing notes](docs/code-signing-policy.md)
- [Interactive mockups](docs/README.md)
- [Roadmap](ROADMAP.md)

## License
AGPL-3.0-or-later, see [LICENSE](LICENSE).

Not affiliated with or endorsed by any hardware maker named here. All trademarks belong to their owners.
