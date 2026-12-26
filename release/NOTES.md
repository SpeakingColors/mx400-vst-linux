**MX400 Controller v0.2.5**

New in 0.2.5
- Linux: the DAW keeps the computer keyboard while you use the window. You can play notes and press the space bar right after turning a knob. Only a text field takes the keys while you type in it. Tested in a stand-in window, not yet in every DAW.
- Seen working on a real MX400 in Bitwig on Linux.

New in 0.2.4, Linux: one data folder for every DAW. ~/.local/share/Studio 87/MX400, also a DAW installed as a Flatpak (Bitwig, Reaper and Ardour from Flathub). What an older version kept elsewhere (~/.config/Studio 87, or a Flatpak DAW's own folder under ~/.var/app) is copied there once, the newer file wins, and the old folder stays with a note in it.

New in 0.2.3: right click any program in the Library to load it, copy it to the User slot you choose, or save it as a file. On a User slot you can also store the loaded sound right there, put a file there, rename or delete. Copy and save are tested against a simulated MX400, not yet on a real one.

New in 0.2.2: the window opens in the size you left it, all text is bigger, program names are read by themselves and shown at the top, and Dual Stereo shows clearly whether you are on program A or B.

Use a Lexicon MX400 almost like a plugin: control it both ways over USB, and send a return track through it.
- Knobs show real values (ms, Hz, dB, BPM) and follow the unit's front panel.
- Browse, load, store, rename and delete programs, for program A and B. The old program is always kept in a file first.
- Back up the whole unit into one file, and restore it.
- Direct I/O (beta): the plugin sends the track to the MX400 through your interface and brings it back. Find my MX400 looks for the pair, Ping latency lets the DAW make up for the delay.
- Return ducker, and surround to stereo depth.
- Your ports and wiring are remembered.
- Fixed: Dual Stereo projects could lose all their settings when opened again. Those projects open correctly now.

**Read this first**
- On a real MX400 reading, backup and store work; the rest is tested against a simulated unit. Start with the read-only steps in docs/CAPTURE-GUIDE.md and make a backup.
- Two-way needs the USB cable. The MX400 has no MIDI OUT, so a 5-pin cable can only send.
- Direct I/O adds delay (the ping shows how much). The DAW makes up for it in playback, not when you play live.
- Projects saved with v0.1 still load.

One zip: installers for Windows (.exe) and macOS (.pkg), Linux (Flatpak extension and a plain .vst3 and .clap), the PDF manual, INSTALL.txt and SHA-256 sums. The installers are unsigned.
