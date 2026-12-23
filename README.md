# MX400 VST for Linux 🐈

<p align="center"><a href="https://ko-fi.com/studio87"><img src="https://raw.githubusercontent.com/SpeakingColors/.github/main/assets/kofi-banner.svg" alt="Support Studio 87 on Ko-fi" width="440"></a></p>

<img src="assets/icon.svg" width="96" align="right" alt="icon">

Free, open source MIDI controller plugin (VST3 and standalone) for the Lexicon MX400 hardware effects unit. Connected by USB it works both ways: it reads programs and names, loads effects, stores and renames programs, and makes and restores full backups. It does not process audio.

<p align="center"><img src="docs/screenshot.png" width="760" alt="MX400 Controller"></p>

## Status
Version 0.2, test build. Checked against a simulated unit (348 map checks, 257 SysEx checks, 60 plugin checks), **not yet tested on a real MX400**.
- **Both ways over USB:** finds the unit, reads the loaded program and all 198 names, follows effect, routing and bypass changes made on the front panel, picks effects and routing by name.
- **Backup and restore:** the whole unit into one file. A restore always makes a fresh backup first.
- **Store and rename** User programs: only after a backup exists. The old program is saved to a file, and the result is read back and checked.
- **One way over a 5-pin cable:** the MX400 has no MIDI OUT, so there the plugin can only send (CC and program change).
- No setting is sent when a project loads, unless you switch on Recall on load.

Not there yet: knobs show raw values from 0 to 127, not milliseconds or Hz, and do not move to the values read from the unit. In Dual Stereo, stored programs and names are those of program A. Graphs are illustrations. Surround trims, ducker and direct I/O are not built.

## Download
See [Releases](../../releases). One zip per release: Windows and macOS installers, Linux Flatpak and .vst3, PDF manual.

## Install notes
- **Windows:** the installer is not signed yet, so SmartScreen may show "Windows protected your PC": click More info, then Run anyway. See the [code signing notes](docs/code-signing-policy.md).
- **macOS:** not signed or notarized by Apple (their program costs money; this project is free). macOS warns the first time; the easy fix is in [macOS install](docs/macos-install.md).
- **Linux:** Flatpak extension for Flatpak DAWs, or copy the .vst3 to `~/.vst3`. Details in INSTALL.txt inside the zip.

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
