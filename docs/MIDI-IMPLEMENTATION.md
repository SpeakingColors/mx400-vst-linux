# Lexicon MX400: MIDI implementation

Status legend used in this file:
- **documented**: printed in the manual named below. Nothing in this file is "captured" yet: the repo holds no capture from an owner's device.
- **untested**: every row. No entry has been tried on a real MX400. Rows marked **(check)** are also ambiguous in the print.
- Lexicon publishes no SysEx format and no value lists for the effect type and routing CCs. Those CCs are left raw (0 to 127); over USB the plugin picks effects and routing by name instead, and sends exact values.
- Compressor in Dual Stereo routing 1 to 4 is not in the printed map. The unit's own effect list has it, so the plugin assumes CC 14, 15 and 16 (21, 22 and 23 for the second effect) for its three controls: **(check)**.

Verified on 2026-11-27 against a copy of the English MX400 User Guide, part number 18-0446V-D (64-page PDF, rendered and read page by page): the MIDI Implementation Chart (p. 45) and all four CC maps (pp. 46, 47, 48 and 49) match the tables in this file row by row, including the Dual Stereo overlap of CC 26, 27 and 28 and the Pong Delay "Tap Ratio" entry, which are printed that way in this edition. The copy came from a third-party site (allfordj.ru), not from Lexicon, because Lexicon's own site was not reachable; it is a mirror of the manufacturer's manual. The MIDI system menu text on pp. 33 and 34 was not re-read line by line. Nothing here has been tested on hardware.

Source: MX400 User Guide (Lexicon part 18-0446V-D, mirror copy; the first transcription used 18-0446-A, 2006), pp. 33-34 (MIDI system menus), p. 45 (MIDI Implementation Chart) and pp. 46-49 (MIDI CC maps). The CC maps are images in the PDF; they were read by eye from rendered pages. Marked **(check)** where the print is odd or ambiguous.

Source tags: every entry below is "documented: MX400 User Guide 18-0446V-D" (page given per section) and **untested on hardware**.

## Basics (chart, p. 45)

| Item | Value |
|---|---|
| Transmitted | Only System Exclusive (chart marks it Yes). Notes, CC, program change, clock and the rest are not transmitted, so the unit cannot be read back over CC |
| Basic channel | Default 1; set 1 to 16, Omni or Off. Two receive channels: A and B |
| Channel B | Only used in Dual Stereo (controls the bottom program, Effects 3 and 4) |
| Mode | Mode 2 (Omni on, mono) |
| Control change | 1 to 127, see maps below |
| Program change | 0 to 98 = programs 1 to 99 |
| Bank select | CC 32: 0 = Factory, 1 = User (chart lists CC 32 only) |
| System exclusive | Transmitted and recognized (Yes), Lexicon editor only. SysEx follows the MIDI channel; if the channel is Off, it is received on all channels |
| MIDI clock | Received, sets delay tempo (needs System > MIDI Clock Sync On; front Tempo button is then disabled) |
| Notes, velocity, aftertouch, pitch bend, song position/select, start/stop | Not recognized |

System menu switches that gate MIDI: MIDI Channel A, MIDI Channel B, MIDI Clock Sync, MIDI Program Receive, MIDI CC Receive. Program change still works with CC Receive off, and CC still works with Program Receive off. (The manual's CC Receive paragraph mistakenly says "MIDI Program Receive"; the filter is for CCs.)

Programs: 99 Factory + 99 User per configuration (Surround, Stereo, Dual Stereo). Files from MX-Edit: `.mx400dsp` (dual stereo), `.mx400stp` (stereo), `.mx400srp` (surround); backup `.m2a` on Windows, `.syx` on Mac. The editor/librarian uses USB or MIDI.

### Unit settings that change how MIDI behaves (System menu, set on the unit, not by MIDI)

- MIDI Channel A and B: 1 to 16, All or Off. The plugin always sends on a concrete channel, so set the unit to the same number.
- MIDI Clock Sync (On or Off), MIDI Program Receive, MIDI CC Receive: must be On for the plugin to have any effect.
- Bypass Select: Dry, Mute, Input Dry, Input Mute. This decides what a bypass message (CC 13, 20, 40 and 120) actually does to the audio.
- Tempo Display: ms or BPM, display only.
- Not controllable by MIDI according to the manual: input source, clock source, analog and digital output modes, output level.

## CC map: how to read it

Each printed CC cell is "A/B": the first CC drives Effect 1, the second Effect 2 (in Dual Stereo: Effects 1 and 2 are Program A on channel A; Effects 3 and 4 are Program B on channel B). The first four parameter columns are the same row for every effect type; their meaning changes with the effect loaded. Every value is 0 to 127 (range not printed).

### Common per effect slot

| Function | Dual Stereo map (p. 46) | Stereo / Routing 5 map (p. 47) |
|---|---|---|
| Mix | 26 / 27 | 27 / 54 |
| Bypass | 13 / 20 | 13 / 40 |
| Tempo (delay effects) | 18 / 25 | 26 / 53 |
| Effect Type | 12 / 19 | 12 / 39 |
| Program (Global) Bypass | 120 | 120 |
| Routing | 28 | 28 |
| Assign A, B, C (knob assigns) | 26/29, 27/30, 28/31 | 29/55, 30/56, 31/57 |

Note: in the Dual Stereo map the printed CCs 26, 27, 28 appear both as Mix/Routing and as Assign A/B/C; the manual does not explain this overlap **(check on hardware)**.

### Dual Stereo effects (p. 46): parameter CCs 14/21, 15/22, 16/23, 17/24

| Effect | 14/21 | 15/22 | 16/23 | 17/24 |
|---|---|---|---|---|
| Small/Large Hall, Small/Large Plate, Chamber, Room, Studio, Ambience, Vocal Hall, Vocal Plate, Drum Hall, Drum Plate, Arena | Pre Delay | Decay / Mid RT | Liveliness | none |
| Gated, Reverse | Pre Delay | Decay | Diffusion | none |
| Spring | Pre Delay | Decay | Boing | none |
| Studio Delay, Mono Delay | Tempo | Delay Time | Feedback | Ducker Threshold |
| Tape Delay | Tempo | Delay Time | Feedback | Smear |
| Pong Delay | Tempo | Delay Time | Feedback | Tap Ratio **(check, as printed)** |
| Modulated Delay | Tempo | Delay Time | Feedback | Modulation Depth |
| Reverse Delay | Tempo | Delay Time | Feedback | Smear |
| Chorus | Speed | Depth | Voices | none |
| Flanger, Phaser | Speed | Depth | Regen | none |
| Tremolo/Pan, Vibrato | Speed | Depth | Phase | none |
| Rotary | Speed | Doppler | Stereo Spread | none |
| Pitch Shift | Shift Amount | Down/Up Shift | High Pass Filter | none |
| Detune | Shift Amount | Shift Amount | Stereo Spread | none |
| De Esser | Ratio | Frequency | Bandwidth | none |

### Stereo and Dual Stereo Routing 5 (pp. 47 and 48)

Page 47: parameter CCs 14/41, 15/42, 16/43, 17/44.

| Effect | 14/41 | 15/42 | 16/43 | 17/44 |
|---|---|---|---|---|
| Hall, Plate, Chamber Reverb | Pre Delay | Mid RT | Size | Shape |
| Room Reverb | Pre Delay | Mid RT | Diffusion | Shape |
| Ambience Reverb | Pre Delay | Size | Diffusion | Shape |
| Gated / Reverse Reverb | Pre Delay | Decay | Diffusion | none |
| Spring Reverb | Pre Delay | Decay | Boing | none |
| Stereo Studio, Mono, Pong, 2-Tap, Modulated, Tape/Reverse Delay | Tempo | Delay Time | Feedback | High Pass Filter (Stereo Studio, Mono, Pong, Modulated); Delay Type (2-Tap); Pan (Tape/Reverse) |
| Chorus | Speed | Depth | Voices | Pre Delay |
| Flanger, Phaser | Speed | Depth | Regen | Waveform |
| Tremolo/Panner | Speed | Depth | Phase | Waveform |
| Rotary | Speed | Stereo Spread | Drive | Rotor Minimum |
| Vibrato | Speed | Depth | Phase | Waveform |
| Pitch Shift / Detune | Shift 1 | Delay 1 | Feedback 1 | Shift 2 |
| DeEsser | Ratio | Frequency | Bandwidth | none |
| Compressor | Ratio | Threshold | Gain | Attack |

Page 48: extra parameters, CCs 18/45 to 25/52.

| Effect | 18/45 | 19/46 | 20/47 | 21/48 | 22/49 | 23/50 | 24/51 | 25/52 |
|---|---|---|---|---|---|---|---|---|
| Hall Reverbs | Spread | RT High Cut | High Cut | Bass Boost Freq | Bass Boost | Diffusion | ER Time | ER Level |
| Plate Reverbs | Spread | RT High Cut | High Cut | Bass Boost Freq | Bass Boost | Diffusion | Feedback Delay | Feedback Level |
| Chamber Reverb | Spread | RT High Cut | High Cut | Bass Boost Freq | Bass Boost | Diffusion | ER Time | ER Level |
| Room Reverb | Spread | RT High Cut | High Cut | ER Time | ER Level | | | |
| Ambience Reverb | Spread | RT High Cut | High Cut | | | | | |
| Gated/Reverse, Spring | none | | | | | | | |
| Stereo Studio Delay | Low Pass Filter | Ducker Level | Ducker Thresh | | | | | |
| Mono Delay | Low Pass Filter | Ducker Level | Ducker Thresh | Pan | | | | |
| Pong Delay | Low Pass Filter | Ducker Level | Ducker Thresh | Tap Ratio | Tap Swap | | | |
| 2-Tap Delay | Tap 1 | Level 1 | Pan 1 | Tap 2 | Level 2 | Pan 2 | | |
| Modulated Delay | Low Pass Filter | Mod Depth | | | | | | |
| Tape / Reverse Delay | Smear | | | | | | | |
| Chorus | Waveform | Diffusion | High Pass Filter | | | | | |
| Flanger | PreDelay | Phase | | | | | | |
| Phaser | Phase Stages | | | | | | | |
| Rotary | Rotor Maximum | Horn Minimum | Horn Maximum | Doppler | | | | |
| Pitch Shift / Detune | Delay 2 | Feedback 2 | Pan 1 | Pan 2 | | | | |
| Compressor | Release | Knee | | | | | | |

Tremolo/Panner, Vibrato, DeEsser: none on this page.

### Surround Hall (p. 49)

| Function | CC |
|---|---|
| Bypass | 13 |
| Mix Front | 26 |
| Mix Rear | 27 |
| Routing | 28 |
| Pre Delay | 14 |
| Mid RT | 15 |
| Size | 16 |
| Spread | 18 |
| RT High Cut | 19 |
| High Cut | 20 |
| Bass Boost Freq | 21 |
| Bass Boost | 22 |
| Diffusion | 23 |
| ER Time | 24 |
| ER Level | 25 |
| Assign A, B, C | 29, 30, 31 |

## Open items

1. CC value ranges and enum encodings (Effect Type list, Routing 1 to 5, Delay Type, Waveform, Bypass on/off thresholds) are not printed.
2. The overlap of CCs 26 to 28 in the Dual Stereo map, and the Pong Delay / Tap Ratio row.
3. SysEx is not published by the maker. The plugin's own implementation (`src/core/Mx400Sysex.h`) is tested against a simulated unit only, see [CAPTURE-GUIDE.md](CAPTURE-GUIDE.md).
4. Quiet time after a program change and the safe message rate are guesses (the plugin uses 120 ms and 5 ms by default); verify on hardware.
5. Which CC the unit really uses on the printed overlap (26 to 28 in the Dual Stereo map) is unknown until tested.

## Plugin behaviour (technical)

- Ports: the chosen output and input are remembered by id and name in the project. If the device is unplugged the port is closed; when it is plugged in again the plugin reopens it, about once a second (matched by id, then by name). No setting is sent on reopen.
- The input port is used for the two-way link. Nothing received is forwarded or echoed, so there is no MIDI feedback loop.
- When both ports open the plugin asks the unit who it is and reads the loaded program. In a DAW the project's own values stay until you press Read loaded program.
- Channels: A and B are stored as 1 to 16 and clamped when a project loads. Program B and channel B are used only in Dual Stereo.
- Parameters: host-automatable parameters keep their ids; ids are not renamed.
- Saved state: carries a `stateVersion` (currently 1). Empty, corrupt or foreign data is ignored; unknown properties are ignored and missing ones use defaults.
