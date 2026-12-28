# Chip Wave

A pocket chiptune studio for Nintendo 3DS and New Nintendo 3DS, by **Shaky Rattle Team**.
Step sequencer, piano roll, mixer and song arranger, with every sound synthesised live.

| First song | Studio | Movement | Playing live | Mixer | Title | My Projects | Exporting | Music player | A song from a friend |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| ![First song with Blip](docs/lesson.png) | ![Piano roll](docs/screenshot.png) | ![Pump and wobble](docs/movement.png) | ![Playing live](docs/jam.png) | ![Mixer](docs/mixer.png) | ![Title screen](docs/title.png) | ![My Projects](docs/projects.png) | ![Exporting a WAV](docs/export.png) | ![Music player](docs/player.png) | ![Receiving a song](docs/gift.png) |

(Pictures rendered by the desktop harness.)

Your guide is **Blip**, the little chip who shares tips on the top screen.

**New to making music?** Tap MY FIRST SONG on the title screen, or MAKE A SONG WITH BLIP in HELP. In a few minutes Blip helps
you make a beat with a drum roll, chords and a melody, then a second pattern with the beat generator, and line them up into a
song. All in the real studio, and what you make is yours to save.

**Looking for something?** HELP has a short page with a picture about every feature, sorted by topic. In the studio, SHOW ME
opens the place a page is about.

- **Drums:** 12 sounds on a step grid, three loudness levels, tone and decay for each. Five kits to switch between: CLASSIC,
  BREAKS, HOUSE, LO-FI and ARCADE. Hold a step to turn it into a fast roll, or to play it slightly early or late.
- **Instruments:** up to 8 tracks, each with its own piano roll. 16 presets to start from, 8 waveforms, attack,
  pluck, release and vibrato. Up to 16 notes sound at once. Keep up to 16 sounds of your own under MY SOUNDS and use
  them in any song.
- **Filter:** a low-pass with resonance for every track, in the SOUND tab. Draw its movement over the pattern with the
  stylus, or sweep it live in JAM with the Circle Pad. BITE makes each note open it for a moment.
- **Movement:** PUMP ducks a track each time the kick hits. WOBBLE sways its filter or pitch in time with the music. Both
  are in the SOUND tab, under MOVE.
- **Key:** optional, 11 scales. The piano roll can show only the notes in the key, and chords are built from it.
- **Transpose:** move the whole song by up to 12 semitones, key included (KEY, then TRANSPOSE SONG), or one instrument by an
  octave (SOUND tab).
- **Demos:** nineteen songs to play, take apart and learn from, from bossa and jazz to jungle, house, rave and UK garage.
- **My Projects:** your songs, received ones and the demos, each on their own shelf. Tap a song to listen, change its name
  or artist, and open, export, share or delete it. Tap + to start a new one.
- **Export:** save a song as a WAV recording or a MIDI file in `/3ds/ChipWave/exports/`, from My Projects or from SHARE in
  the project menu. Blip puts on a show while you wait.
- **Send to a friend:** songs fly to another 3DS nearby over local wireless, no router needed. On one console, pick a song
  in My Projects and tap SHARE; on the other, tap MY PROJECTS, then RECEIVE. A received song never replaces one of yours.
- **Timing:** 60 to 180 BPM, nine time signatures from 2/4 to 12/8, and swing on 16ths or 8ths.
- **Patterns:** 1 to 4 bars each, up to 99 per project, arranged into a song of up to 128 parts. Hold a part to drag it.
  EDIT PART mutes tracks in one part only, fades it in or out, or ends it with a drum fill.
- **Generators:** GEN writes chord progressions, bass lines or drum beats. Six moods, twelve rhythms and eight
  beat styles, 1 to 4 bars long, always in the project's key, previewed in place before you keep them.
  Tap a chord to hear it, re-roll it on its own, or lock it and roll the rest.
- **Select and copy:** SELECT in the EDIT tab (the dotted box on instruments). Draw a box around notes or drum hits, then drag
  them, delete them, or copy them into another bar, pattern or track.
- **Variations:** VARY, next to it, changes a few notes or hits of the selection or the whole track. Hear it, roll again,
  then keep or cancel it.
- **Updates:** new versions arrive over Wi-Fi, by rocket.
- **Artist name:** Blip asks for yours on first launch. It signs new projects and shows in the music player. Change it in
  SETTINGS, or for one project under ARTIST in the project menu.
- **Play it live:** the JAM tab has drum pads and a piano. Press REC, wait for the count-in and play while the pattern
  loops. Every round adds more, notes snap to the beat, and undo takes back one round.
  It learns whether you tap early or late. Press a pad or key near the bottom for loud, near the top for soft.
- **Slides:** a note can bend in from the one before, in the piano roll or by dragging across the keys in JAM.
- **Mixer:** a channel strip per track with fader, level meter, pan, echo, mute and solo. The echo follows the tempo.
- **Undo and redo:** the last 24 edits of any kind, from a single note to a removed track. Of the changes to a whole song at
  once, such as transposing it, the last four are kept.
- **Autosave:** unsaved work is backed up a moment after you stop editing. If the battery dies or the app closes, Blip has
  your song at the next start. Your saved files are only changed when you save.

## Install

You need a 3DS with custom firmware. If yours isn't set up yet, follow [3ds.hacks.guide](https://3ds.hacks.guide).

### From the 3DS

<img src="docs/install-qr.png" alt="QR code that installs the latest version of Chip Wave" width="235" align="right">

Scan this code with [3dsDL](https://github.com/ankushKun/3dsDL), and nothing has to be copied from a computer:

1. Connect the 3DS to Wi-Fi and open 3dsDL.
2. Choose **Scan QR Code** and point the camera at this code.
3. Press **Download**, then choose to install it.

FBI works too: **Remote Install**, then **Scan QR Code**.

It always installs the [latest release](https://github.com/shakyrattle/Chip-Wave/releases/latest), as an app on the HOME Menu.

### Updates

From version 0.10 on, Chip Wave updates itself. Once a day it looks for a new version, and Blip tells you on the title screen
when there is one. Nothing is installed until you say so. To look right away, tap SETTINGS, then UPDATE; the switch for the
daily look is there too. Your songs stay as they are. If you have 0.9, scan the code above once more to get there.

<br clear="right">

### From a computer

Download one of the two versions from the [latest release](https://github.com/shakyrattle/Chip-Wave/releases/latest):

- **HOME Menu:** put `chipwave.cia` anywhere on the SD card and install it with a title installer such as FBI.
- **Homebrew Launcher:** copy `chipwave.3dsx` into the `3ds` folder.

Both share the same songs, in `/3ds/ChipWave/` on the SD card.

**No sound?** Homebrew audio needs the console's DSP firmware dumped once: press L + Down + Select
for the Rosalina menu, then Miscellaneous options > Dump DSP firmware. Chip Wave still opens
without it, and says so.

## Build

Install devkitPro's `3ds-dev` group and `3ds-curl`, then:

    make            # chipwave.3dsx
    make send       # send it to a console with 3dslink (press Y in the Homebrew Launcher first)
    make send IP=192.168.1.23   # same, if the console isn't found automatically
    make check      # desktop checks on a Mac or PC with clang++ and zlib

`make release` gathers everything a GitHub release needs in `release/`. The version is in `source/ui/version.h` and its
changes in `CHANGELOG.md`. Every release must carry `update.txt`, which is how the app finds it. `make send-old` sends a
separate copy that believes it is version 0.9.1, to try updating to the latest release. `make check-https` tries the
download code on a computer.

`make cia` builds the HOME Menu version. It needs [makerom](https://github.com/3DSGuy/Project_CTR/releases) and
[bannertool](https://github.com/carstene1ns/3ds-bannertool/releases) in `tools/bin`. `make banner` redraws its banner and
jingle, and `swift tools/make_qr.swift docs/install-qr.png` its QR code. After changing the name or icon, add 1024 to
`CIA_VERSION` in the Makefile, or the HOME Menu keeps showing the old ones.

## Controls

In the mixer, D-Pad left/right picks a track, up/down sets its volume, Circle Pad up/down its echo, and A mutes it. Elsewhere:

| Button | Action | | Button | Action |
|---|---|---|---|---|
| START | Play / pause | | X | Next pattern |
| B | Stop and rewind | | Y | Metronome |
| A | Add or remove a step or note. Hold it on a drum step for rolls and timing | | SELECT | Project menu |
| A + D-Pad | Stretch or move a note | | Circle Pad up/down | Scroll the piano roll |
| D-Pad | Move cursor | | Circle Pad left/right | Tempo |
| L / R | Change track | | ZL / ZR (New 3DS) | Change tab |

Hold **X** in the studio, and the D-Pad goes to every button and slider on the screen: A presses, left and right move a slider,
and B ends it. In the SOUND tab the D-Pad always works this way.

To select in the EDIT tab, hold **Y** and draw a box with the D-Pad. Then hold **A**: the D-Pad moves the selection, X copies,
Y pastes and B deletes. B alone ends selecting.

In the JAM tab every button is a drum pad or a piano key, except START, which records, and SELECT, which goes back to EDIT.
ZL and ZR change the octave of the piano. Hold the Circle Pad up to play softly, or down to play loudly.
Push it left to close the track's filter, right to open it.

Everything also works by touch. Drums: tap steps, drag along a row to paint, or hold a step for rolls and timing. Piano roll: tap empty
space to add a note and drag sideways to stretch it, drag a note to move it, drag its right end to
resize it, tap it to remove it. Tap the keys on the left to listen, drag them to scroll. Double tap any slider to
reset it. A pattern
chosen while playing starts on the next bar. Tap the tempo for swing, time signature and metronome, KEY under the piano roll to
choose a key, the pattern number to copy, resize or delete patterns, and + next to the tracks to add an instrument. LOOP repeats one pattern; SONG plays the arrangement.

## How it fits together

| Folder | Contents |
|---|---|
| `source/core` | Project data, file format, synth, sequencer, export and the transfer protocol. Plain C++. |
| `source/ui` | Title, studio, player, menus, widgets, sharing, and all pixel art as text. Plain C++. |
| `source/platform` | citro2d drawing, NDSP streaming thread, SD card, local wireless, HTTPS and installing updates. |
| `tools/host` | Desktop checks. The UI runs in a software renderer and writes PNGs. |

- **Audio:** 22050 Hz stereo 16-bit, in four queued buffers of 256 samples (about 46 ms). A thread
  with higher priority than the UI refills them. The UI only passes it copies and commands under a short lock.
- **Timing:** an integer clock carries remainders from step to step, so tempo never drifts. Swing moves
  steps by whole clock units in pairs that cancel out.
- **Rolls and nudges:** each step plans its hits on the same clock, along with the early hits of the step after it.
- **Song transfer:** UDS (the system's local play service) on its own thread. The receiver asks for the pieces it is
  missing until all have arrived, then the project goes through the same validation as a file.
- **Backup:** `backup.dat` in the same folder, written 8 KB per frame and swapped in once complete. Saving, or leaving a
  project on purpose, removes it.
- **Updates:** the newest GitHub release describes itself in `update.txt`. The file is fetched over HTTPS (curl and Mbed TLS,
  certificates checked) and its size and CRC-32 are checked before its last piece is written. The old `.3dsx` stays
  until the new one is complete; a CIA goes through the system's own installer.
- **Projects:** `sdmc:/3ds/ChipWave/<name>.cwp`, versioned with a CRC-32. Files are fully validated
  before they replace anything in memory, and saves are written to a new file first. Projects from
  every earlier version still open. Settings live in `settings.txt` and your
  own sounds in `sounds.txt`, in the same folder.

## Transparency

AI was used for part of this project's development: Claude, Anthropic's AI model, helped write the code base. The ideas, the direction and the testing on real hardware come from the Shaky Rattle Team.
