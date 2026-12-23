# First test on a real MX400

The two-way link has only been tested against a simulated unit. Do the read-only part first.

## Before you start
- Use the MX400's USB cable. Its 5-pin sockets are MIDI IN and MIDI THRU, so nothing can be read back through them.
- On Windows the unit needs its own USB driver, which comes with MX-Edit. Close MX-Edit before you open the plugin.

## 1. Read only (changes nothing on the unit)
1. Settings: choose the MX400 as output and as input. The status at the top right should say "connected both ways".
2. Library: press Read loaded program. The effects and routing should match the unit's display.
3. Library: press Read names. Compare a few names with the unit.
4. Panel: compare the values with the unit's display. Turn a knob and a bypass on the unit: the plugin should follow. Turn one in the plugin: the unit should follow.
5. Library: press Back up the MX400. Keep the file somewhere safe.

## 2. Writing (only after the backup worked)
1. Pick a User program you do not need, press Store here, and check it on the unit.
2. Restore a backup last.

## 3. Sound (Direct I/O)
1. Turn your monitors down. Load the plugin alone on a return track and choose Direct I/O.
2. Press Find my MX400, or choose the pair yourself and press Ping latency. The mixer of your interface (TotalMix for RME) has to pass that pair 1:1.
3. Set Mix 1 (and Mix 2) to 99 so only the effect comes back.

## If something does not work
Settings, Export debug info writes a text file with the last messages. Library, Save all keeps what the unit sent.
