# Roadmap: MX400 controller

## Done
- [x] v0.1: CC maps from the manual, program change, safe sending, notes and favourites, installers
- [x] v0.2: two-way link over USB: identity, loaded program, names, effect and routing by name, bypass both ways
- [x] v0.2: whole-unit backup and restore, store and rename with read-back check
- [x] v0.2: real units on every knob, exact values both ways, typed values, tap tempo, graphs drawn from the real values
- [x] v0.2: program A and B in Dual Stereo; load, delete and single program files
- [x] v0.2: Direct I/O with latency ping and Find my MX400, return ducker, surround depth, remembered setup, recall on load
- [x] v0.2.1: CLAP version
- [x] v0.2.3: right click menu on every program: load, copy to a chosen slot, save as a file, store, put a file
- [x] v0.2.2: the window keeps its size, bigger text
- [x] Real unit, 2026-12-23: found over USB, both programs read, mix changed and put back, found on its ADAT pair by Find my MX400 (Windows, Ableton Live)

## Needs the real unit
- [ ] The read-only test in docs/CAPTURE-GUIDE.md, then store and restore
- [ ] Real values against the unit's own display, a few per effect
- [ ] Direct I/O on Windows (WASAPI next to ASIO), macOS and Linux (JACK or PipeWire, ALSA)
- [ ] Every CC, the channels, and program change timing

## Next
- [ ] Manual tour with numbered badges per control

## Not possible
- Trims per surround channel, centre and LFE: the MX400 has four surround outputs with one front and one rear mix, nothing more.
