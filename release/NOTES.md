**MX400 Controller v0.2.0 (test build)**

New: it now talks both ways with a Lexicon MX400 over USB.
- Reads the loaded program and all program names, and follows effect, routing and bypass changes made on the front panel.
- Pick effects and routing by name.
- Back up the whole unit into one file, and restore it.
- Store and rename User programs. The old one is saved first, and the result is read back and checked.

**Read this first**
- Tested against a simulated unit, **not yet on a real MX400**. Start with the read-only steps in docs/CAPTURE-GUIDE.md and make a backup.
- Two-way needs the USB cable. The MX400 has no MIDI OUT, so a 5-pin cable can only send.
- Knobs still show raw values from 0 to 127 and do not follow the unit.
- Not built yet: surround trims, ducker, direct I/O.
- Projects saved with v0.1 still load.

One zip: installers for Windows (.exe) and macOS (.pkg), Linux (Flatpak extension and a plain .vst3), the PDF manual, INSTALL.txt and SHA-256 sums. The installers are unsigned.
