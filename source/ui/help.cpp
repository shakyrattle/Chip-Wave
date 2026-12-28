// HELP: a small book about everything. The touch screen turns the pages, the top screen shows them, each with a moving picture.
#include "app.h"
#include "../platform/audio.h"
#include "scenery.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace ui;

namespace {
enum Pic : uint8_t {
	STEPS, // rows of drum steps, split by '/': o soft, x mid, X loud, 2 3 4 a roll, < early, > late
	NOTES, // "step row length" for each note, split by ',': a '/' in front slides it in
	PARTS, // the numbers of the patterns in a song
	KEYS,  // what the buttons do: "START=PLAY|B=STOP"
	PATH,  // boxes with arrows between them: "EDIT>SONG"
	CURVE, // p pump, w wobble, s sweep, e echo, f fades, a the shape of a note
	FADERS, SWING, WAVES, BIG // BIG: one icon
};
enum Go : uint8_t { NOWHERE, DRUM_GRID, ROLL, TONES, FILTERS, MOVES, KITS_TAB, MIX, JAM, SONG, PATTERNS, TIMING, KEYS_PAGE, TRANSPOSE, BEATS, CHORDS, PRESET_LIST, ADD_TRACK, PART, SHARING, SELECTING };
struct Entry { const char *name, *where, *line[3]; Pic pic; const char* show; Go go; int icon; };
struct Topic { const char* name; Spr icon; Color c; const char* about[2]; int count; const Entry* entry; };

// Lines of 43 letters at most, names of 22.
constexpr Entry START[] = {
	{"HOW A SONG IS MADE", "", {"DRAW BEATS AND NOTES IN EDIT. THAT MAKES", "A PATTERN. MAKE A FEW OF THEM, THEN LINE", "THEM UP IN THE SONG TAB."}, PATH, "EDIT>PATTERNS>SONG", DRUM_GRID, 0},
	{"PLAY AND STOP", "TOP LEFT", {"START PLAYS AND PAUSES, ON ANY PAGE OF", "THE STUDIO. B STOPS AND GOES BACK TO THE", "BEGINNING."}, KEYS, "START=PLAY, PAUSE|B=STOP", NOWHERE, 0},
	{"LOOP OR SONG", "TOP LEFT", {"LOOP REPEATS THE PATTERN YOU WORK ON.", "TAP IT TO SWITCH TO SONG, WHICH PLAYS ALL", "THE PARTS OF THE SONG TAB."}, PARTS, "1 2 1 3 2 1", NOWHERE, 0},
	{"TEMPO", "TAP THE BPM", {"HOW FAST THE MUSIC IS, IN BEATS PER MINUTE.", "THE CIRCLE PAD, LEFT AND RIGHT, CHANGES IT", "WHILE YOU EDIT."}, STEPS, "X...x...X...x...", TIMING, 0},
	{"SWING", "TAP THE BPM", {"MAKES EVERY OTHER STEP A LITTLE LATE, SO", "THE BEAT LEANS BACK. ON 1/16 IT IS SUBTLE,", "ON 1/8 IT IS JAZZ."}, SWING, "", TIMING, 0},
	{"TIME SIGNATURE", "TAP THE BPM", {"4/4 IS THE USUAL. 3/4 IS A WALTZ, 6/8", "ROCKS LIKE A BOAT. NOTES THAT DON'T FIT", "A SHORTER BAR ARE CUT, BUT UNDO HELPS."}, STEPS, "X...o...o...", TIMING, 0},
	{"METRONOME", "TAP THE BPM, OR Y", {"A CLICK ON EVERY BEAT, TO KEEP YOU IN TIME.", "IT IS NEVER PART OF YOUR SONG.", ""}, BIG, "", TIMING, S_METRO},
	{"UNDO AND REDO", "TOP RIGHT", {"THE CURLED ARROWS TAKE BACK YOUR LAST 24", "CHANGES, EVEN A DELETED PATTERN. SO TRY", "ANYTHING YOU LIKE!"}, BIG, "", NOWHERE, S_UNDO},
	{"SLIDERS", "EVERYWHERE", {"DRAG THEM, OR TAP WHERE YOU WANT THEM.", "TAP TWICE QUICKLY TO GO BACK TO HOW THEY", "STARTED."}, FADERS, "", NOWHERE, 0},
};
constexpr Entry DRUMS_[] = {
	{"ADD A HIT", "EDIT, DRUMS", {"EVERY ROW IS A DRUM, EVERY BOX A MOMENT.", "THEY PLAY FROM LEFT TO RIGHT. TAP A BOX TO", "FILL IT, AND AGAIN TO EMPTY IT."}, STEPS, "x...x...x...x.../....x.......x...", DRUM_GRID, 0},
	{"PAINT A ROW", "EDIT, DRUMS", {"DRAG ALONG A ROW TO FILL MANY BOXES AT", "ONCE. START ON A FULL ONE TO ERASE.", ""}, STEPS, "................/xxxxxxxxxxxxxxxx", DRUM_GRID, 0},
	{"SOFT, MID, LOUD", "EDIT, BOTTOM LEFT", {"THE YELLOW BUTTON SETS HOW HARD NEW HITS", "ARE. THE DOTS ON A STEP SHOW ITS LOUDNESS.", "A MIX OF THEM SOUNDS MORE HUMAN."}, STEPS, "XoxoXoxoXoxoXoxo", DRUM_GRID, 0},
	{"ROLLS", "HOLD A STEP", {"HOLD A STEP, OR HOLD A ON IT, AND PICK X2,", "X3 OR X4: THAT MANY FAST HITS IN ONE STEP.", "GREAT ON HI-HATS, AND BEFORE A SNARE."}, STEPS, "x.x.x.3.x.x.x.4.", DRUM_GRID, 0},
	{"EARLY AND LATE", "HOLD A STEP", {"THE SAME POP-UP MOVES A HIT A LITTLE.", "A LATE SNARE FEELS LAZY, AN EARLY ONE", "PUSHES FORWARD."}, STEPS, "x.....x...x...../....>.......<...", DRUM_GRID, 0},
	{"FILL AND CLEAR", "EDIT, AT THE BOTTOM", {"FILL PUTS A HIT ON EVERY 4TH STEP OF THE", "ROW. AGAIN: EVERY 2ND, THEN ALL OF THEM.", "CLEAR EMPTIES THE ROW."}, STEPS, "x...x...x...x.../x.x.x.x.x.x.x.x./xxxxxxxxxxxxxxxx", DRUM_GRID, 0},
	{"BEAT GENERATOR", "EDIT, DRUMS, GEN", {"PICK ONE OF 8 STYLES AND HEAR IT RIGHT", "AWAY. ENERGY MAKES IT BUSIER, ROLL MAKES A", "NEW ONE. KEEP IT, OR CANCEL."}, PATH, "GEN>STYLE>KEEP", BEATS, 0},
	{"DRUM KITS", "SOUND, DRUMS", {"FIVE KITS, FROM CLASSIC TO ARCADE. YOUR", "BEAT STAYS THE SAME, ONLY THE SOUND", "CHANGES."}, BIG, "", KITS_TAB, S_KICK},
	{"TUNE A DRUM", "SOUND, DRUMS", {"TAP A PAD, THEN SET ITS TONE (HIGH OR LOW),", "DECAY (SHORT OR LONG) AND VOLUME, OR MUTE", "JUST THAT ONE."}, FADERS, "", KITS_TAB, 0},
};
constexpr Entry NOTES_[] = {
	{"ADD A NOTE", "EDIT", {"HIGHER UP IS A HIGHER NOTE. TAP AN EMPTY", "PLACE TO ADD ONE, AND TAP IT AGAIN TO", "TAKE IT AWAY."}, NOTES, "0 2 2,4 4 2,8 5 2,12 3 2", ROLL, 0},
	{"STRETCH AND MOVE", "EDIT", {"DRAG SIDEWAYS WHILE ADDING A NOTE TO MAKE", "IT LONGER. LATER, DRAG ITS RIGHT END, OR", "ITS MIDDLE TO MOVE IT."}, NOTES, "0 2 6,8 5 8", ROLL, 0},
	{"SEE MORE NOTES", "EDIT, LEFT EDGE", {"TAP THE KEYS ON THE LEFT TO HEAR THEM, AND", "DRAG THEM TO SCROLL. RED ARROWS TELL YOU", "THAT THERE ARE NOTES FURTHER UP OR DOWN."}, KEYS, "CIRCLE PAD=SCROLL|D-PAD=MOVE CURSOR", ROLL, 0},
	{"WHOLE CHORDS", "EDIT, NOTE BUTTON", {"TAP NOTE UNTIL IT SAYS CHORD OR 7TH. NOW", "ONE TAP ADDS THREE OR FOUR NOTES THAT", "BELONG TOGETHER."}, NOTES, "0 1 6,0 3 6,0 5 6,8 0 7,8 2 7,8 4 7", ROLL, 0},
	{"PICK A KEY", "EDIT, KEY", {"A KEY IS A FAMILY OF NOTES THAT FIT. PICK", "ONE, AND ONLY ITS NOTES ARE SHOWN: IT'S", "HARD TO GO WRONG."}, NOTES, "0 0 2,2 1 2,4 2 2,6 3 2,8 4 2,10 5 2,12 6 2,14 7 2", KEYS_PAGE, 0},
	{"SLIDES", "EDIT, SLIDE", {"WITH SLIDE ON, A NOTE BENDS IN FROM THE ONE", "BEFORE INSTEAD OF STARTING FRESH. LOVELY", "ON BASS AND LEAD."}, NOTES, "0 2 4,/4 5 4,8 3 4,/12 6 4", ROLL, 0},
	{"CHORD GENERATOR", "EDIT, GEN", {"PICK A MOOD AND A RHYTHM. TAP A CHORD TO", "HEAR IT, LOCK THE ONES YOU LOVE AND ROLL", "THE REST."}, PATH, "GEN>MOOD>LOCK>ROLL", CHORDS, 0},
	{"BASS LINES", "EDIT, BASS, GEN", {"ON A BASS TRACK, GEN WRITES A BASS LINE", "INSTEAD. IT FOLLOWS THE CHORDS YOU MADE", "WITH THE CHORD GENERATOR."}, NOTES, "0 1 2,3 1 1,6 1 2,8 0 2,11 0 1,14 2 2", NOWHERE, 0},
	{"UP OR DOWN AN OCTAVE", "SOUND, TONE", {"MOVES EVERY NOTE OF ONE INSTRUMENT AN", "OCTAVE, IN ALL PATTERNS.", ""}, NOTES, "0 0 3,4 2 3,8 4 3,12 7 3", TONES, 0},
	{"TRANSPOSE THE SONG", "EDIT, KEY", {"MOVES THE WHOLE SONG UP OR DOWN, KEY", "INCLUDED. HANDY TO SING ALONG. THE DRUMS", "STAY AS THEY ARE."}, PATH, "KEY>TRANSPOSE SONG", TRANSPOSE, 0},
};
constexpr Entry SOUNDS_[] = {
	{"ADD AN INSTRUMENT", "+ BESIDE THE TRACKS", {"A SONG CAN HAVE 8 INSTRUMENTS AND THE", "DRUMS. THERE ARE 16 TO CHOOSE FROM, AND", "EACH GETS ITS OWN TRACK."}, PATH, "+>PICK ONE", ADD_TRACK, 0},
	{"CHANGE OR REMOVE ONE", "SOUND, ITS NAME", {"TAP THE INSTRUMENT'S NAME TO SWAP IT FOR", "ANOTHER. THE NOTES STAY. REMOVE TRACK IS", "ON THE SAME PAGE."}, PATH, "SOUND>ITS NAME", PRESET_LIST, 0},
	{"THE 8 WAVES", "SOUND, TONE", {"THE BASIC COLOUR OF A SOUND. SQUARE AND", "PULSE ARE CLASSIC GAME MUSIC, SAW IS", "BRIGHT, TRIANGLE AND SOFT ARE ROUND."}, WAVES, "", TONES, 0},
	{"SHAPE A SOUND", "SOUND, TONE", {"ATTACK: HOW SLOWLY IT STARTS. RELEASE: HOW", "LONG IT RINGS. PLUCK FADES IT LIKE A", "GUITAR STRING, VIBRATO MAKES IT SING."}, CURVE, "a", TONES, 0},
	{"FILTER", "SOUND, FILTER", {"CUTOFF TAKES AWAY THE BRIGHT PART.", "RESONANCE ADDS A WHISTLE AT THE EDGE. BITE", "OPENS IT FOR A MOMENT ON EVERY NOTE."}, FADERS, "", FILTERS, 0},
	{"DRAW A SWEEP", "SOUND, FILTER", {"DRAW IN THE BOX TO OPEN AND CLOSE THE", "FILTER OVER THE PATTERN, OR TAP RISE, FALL", "OR WAVE."}, CURVE, "s", FILTERS, 0},
	{"PUMP", "SOUND, MOVE", {"THE TRACK DUCKS EACH TIME THE KICK HITS,", "AND SWELLS BACK. THE SOUND OF HOUSE MUSIC.", "TRY IT ON CHORDS AND PADS."}, CURVE, "p", MOVES, 0},
	{"WOBBLE", "SOUND, MOVE", {"SWAYS THE FILTER OR THE PITCH IN TIME WITH", "THE MUSIC. A SLOW, SMALL PITCH WOBBLE", "SOUNDS LIKE AN OLD TAPE."}, CURVE, "w", MOVES, 0},
	{"MY SOUNDS", "SOUND, ITS NAME", {"KEEP UP TO 16 SOUNDS OF YOUR OWN. THEY ARE", "THERE IN EVERY SONG YOU MAKE.", ""}, PATH, "ITS NAME>MY SOUNDS>+", PRESET_LIST, 0},
};
constexpr Entry MIXER_[] = {
	{"VOLUME", "MIXER", {"ONE FADER PER TRACK. THE BAR NEXT TO IT", "SHOWS HOW LOUD IT IS. IF A TRACK GETS LOST,", "TURN THE OTHERS DOWN A LITTLE."}, FADERS, "", MIX, 0},
	{"MUTE AND SOLO", "MIXER, M AND S", {"M SILENCES A TRACK. S PLAYS ONLY THAT ONE,", "TO LISTEN CLOSELY.", ""}, KEYS, "M=MUTE|S=SOLO|A=MUTE", MIX, 0},
	{"LEFT AND RIGHT", "MIXER, TOP SLIDERS", {"PAN PUTS A TRACK MORE TO THE LEFT OR TO THE", "RIGHT. KEEP KICK AND BASS IN THE MIDDLE.", "BEST WITH HEADPHONES!"}, BIG, "", MIX, S_PHONES},
	{"ECHO", "MIXER, BLUE SLIDERS", {"HOW MUCH OF A TRACK GOES INTO THE ECHO.", "BELOW, SET HOW OFTEN IT REPEATS AND HOW", "SLOWLY IT FADES. IT FOLLOWS THE TEMPO."}, CURVE, "e", MIX, 0},
};
constexpr Entry JAM_[] = {
	{"PLAY LIVE", "JAM", {"DRUM PADS, OR A PIANO FOR THE OTHER TRACKS.", "EVERY BUTTON PLAYS TOO. TOUCH LOW FOR", "LOUD, HIGH FOR SOFT."}, KEYS, "SELECT=BACK TO EDIT|START=RECORD", JAM, 0},
	{"RECORD", "JAM, REC", {"WAIT FOR THE COUNT-IN, THEN PLAY. THE LOOP", "GOES ON, AND EVERY ROUND ADDS MORE. UNDO", "TAKES BACK ONE ROUND."}, PATH, "REC>3, 2, 1>PLAY", JAM, 0},
	{"SNAP AND CLICK", "JAM", {"SNAP PUTS WHAT YOU PLAY ON THE BEAT: 1/16", "IS FREE, 1/4 IS STRICT. CLICK IS THE", "METRONOME WHILE RECORDING."}, STEPS, "x..x..x...x.x...", JAM, 0},
	{"SLIDE AND OCTAVES", "JAM, INSTRUMENTS", {"WITH SLIDE ON, DRAG ACROSS THE KEYS TO BEND", "FROM NOTE TO NOTE. < AND >, OR ZL AND ZR,", "CHANGE THE OCTAVE."}, NOTES, "0 1 4,/4 4 4,/8 2 4,/12 6 4", JAM, 0},
	{"SWEEP THE FILTER", "JAM, CIRCLE PAD", {"PUSH LEFT TO CLOSE THE FILTER, RIGHT TO", "OPEN IT. WHILE RECORDING, THE SWEEP IS KEPT", "WITH YOUR NOTES."}, CURVE, "s", JAM, 0},
};
constexpr Entry PATTERNS_[] = {
	{"WHAT IS A PATTERN?", "TOP, THE NUMBER", {"ONE TO FOUR BARS OF MUSIC, WITH EVERY TRACK", "IN IT. A SONG PLAYS THEM IN ANY ORDER, AS", "OFTEN AS YOU LIKE."}, PARTS, "1 2 3 4", PATTERNS, 0},
	{"NEW AND COPY", "TAP THE NUMBER", {"NEW STARTS EMPTY. COPY STARTS WITH WHAT YOU", "HAVE, SO YOU CAN CHANGE ONLY A LITTLE. A", "VERSE BECOMES A CHORUS THIS WAY."}, PATH, "1>COPY>2", PATTERNS, 0},
	{"LONGER PATTERNS", "EDIT, + BAR", {"+ BAR MAKES A PATTERN LONGER, UP TO 4 BARS,", "AND COPIES THE LAST ONE. TAP 1, 2, 3 OR 4", "TO SEE A BAR, THE BIN TO REMOVE IT."}, NOTES, "0 2 3,4 4 3,8 2 3,12 5 3", PATTERNS, 0},
	{"CHANGE WHILE PLAYING", "TOP, < AND >", {"PICK ANOTHER PATTERN WHILE IT PLAYS. IT", "WAITS FOR THE NEXT BAR, SO THE BEAT NEVER", "STUMBLES. X GOES TO THE NEXT ONE."}, KEYS, "X=NEXT PATTERN", PATTERNS, 0},
	{"SELECT MANY AT ONCE", "EDIT, DOTTED BOX", {"DRAW A BOX AROUND NOTES OR DRUM HITS, THEN", "DRAG THEM TOGETHER. TAP A DRUM'S NAME FOR", "ITS WHOLE ROW, OR ALL FOR THE TRACK."}, PATH, "SELECT>BOX>DRAG", SELECTING, 0},
	{"COPY AND PASTE", "EDIT, DOTTED BOX", {"PASTE INTO ANOTHER BAR, PATTERN OR TRACK.", "IN THE SAME BAR, IT GOES RIGHT AFTER THE", "FIRST ONE."}, STEPS, "x..x..x........./x..x..x.x..x..x.", SELECTING, 0},
	{"VARY", "EDIT, DOTTED BOX", {"CHANGES A FEW NOTES OR HITS, SO A LOOP", "STAYS FRESH. HEAR IT, ROLL FOR ANOTHER,", "THEN KEEP IT OR CANCEL."}, PATH, "SELECT>VARY>KEEP", SELECTING, 0},
};
constexpr Entry SONG_[] = {
	{"LINE UP PATTERNS", "SONG", {"EACH BOX PLAYS THE PATTERN WITH ITS NUMBER.", "TAP A BOX TO CHOOSE ONE, + ADDS IT AT THE", "END. < AND > CHANGE A BOX."}, PARTS, "1 1 2 1 3 2 1", SONG, 0},
	{"MOVE A PART", "SONG", {"HOLD A BOX FOR A MOMENT, THEN DRAG IT.", "THE OTHERS MAKE ROOM. COPY AND REMOVE ARE", "BELOW."}, PARTS, "1 2 3 2 1", SONG, 0},
	{"EDIT A PART", "SONG, EDIT PART", {"CHOOSE WHICH TRACKS PLAY IN THIS PART ONLY.", "START WITH A FEW, AND LET THE OTHERS JOIN:", "ONE PATTERN BECOMES A WHOLE SONG."}, PATH, "SONG>A PART>EDIT PART", PART, 0},
	{"FADES AND FILLS", "SONG, EDIT PART", {"A PART CAN FADE IN OR OUT. DRUM FILL ENDS", "IT WITH A LITTLE SOLO THAT LEADS INTO THE", "NEXT ONE."}, CURVE, "f", PART, 0},
};
constexpr Entry SHARE_[] = {
	{"SAVE A SONG", "MENU, SAVE", {"YOUR SONG GOES ON THE SD CARD. A STAR NEXT", "TO ITS NAME MEANS THAT THERE ARE CHANGES", "YOU HAVEN'T SAVED."}, PATH, "SELECT>SAVE", NOWHERE, 0},
	{"MY PROJECTS", "TITLE OR MENU", {"ALL YOUR SONGS AS CASSETTES, WITH THE", "DEMOS AND THOSE YOU RECEIVED. TAP ONE TO", "HEAR IT, RENAME IT, OPEN IT OR DELETE IT."}, BIG, "", NOWHERE, S_FOLDER},
	{"SEND TO A FRIEND", "MENU, SHARE", {"SENDS THE SONG TO ANOTHER 3DS NEARBY. YOUR", "FRIEND TAPS MY PROJECTS, THEN RECEIVE. NO", "INTERNET NEEDED."}, BIG, "", SHARING, S_WIFI},
	{"EXPORT WAV", "MENU, SHARE", {"A RECORDING OF YOUR SONG FOR ANY PHONE OR", "COMPUTER. FIND IT ON THE SD CARD IN", "/3DS/CHIPWAVE/EXPORTS."}, BIG, "", SHARING, S_SPEAKER},
	{"EXPORT MIDI", "MENU, SHARE", {"ONLY THE NOTES, FOR OTHER MUSIC PROGRAMS.", "IT GOES IN THE SAME FOLDER.", ""}, BIG, "", SHARING, S_LEAD},
};
constexpr Entry BUTTONS_[] = {
	{"IN EDIT", "", {"HOLD A AND PRESS THE D-PAD TO STRETCH A", "NOTE OR MOVE IT. HOLD A ON A DRUM STEP FOR", "ROLLS AND TIMING."}, KEYS, "A=ADD, REMOVE|D-PAD=MOVE|X=NEXT PATTERN|Y=METRONOME|L R=TRACK|ZL ZR=TAB", NOWHERE, 0},
	{"IN THE STUDIO", "", {"THESE WORK ON EVERY TAB BUT JAM. THE CIRCLE", "PAD SCROLLS THE NOTES UP AND DOWN, AND", "CHANGES THE TEMPO LEFT AND RIGHT."}, KEYS, "START=PLAY, PAUSE|B=STOP|SELECT=MENU|CIRCLE=TEMPO", NOWHERE, 0},
	{"IN THE MIXER", "MIXER", {"NO STYLUS NEEDED: PICK A TRACK, THEN SET", "ITS VOLUME AND ITS ECHO.", ""}, KEYS, "< >=TRACK|UP DOWN=VOLUME|CIRCLE=ECHO|A=MUTE", MIX, 0},
	{"IN THE SONG TAB", "SONG", {"THE D-PAD MOVES FROM PART TO PART. A OPENS", "THE PART IN EDIT, OR ADDS ONE ON THE +.", ""}, KEYS, "D-PAD=MOVE|A=OPEN, ADD|START=PLAY", SONG, 0},
	{"IN JAM", "JAM", {"EVERYTHING IS A DRUM OR A KEY! HOLD THE", "CIRCLE PAD UP TO PLAY SOFTLY, DOWN TO PLAY", "LOUDLY."}, KEYS, "START=RECORD|SELECT=EDIT|ZL ZR=OCTAVE|CIRCLE=FILTER", JAM, 0},
	{"IN MENUS", "", {"MOVE WITH THE D-PAD. A CHOOSES, B GOES", "BACK.", ""}, KEYS, "A=CHOOSE|B=BACK", NOWHERE, 0},
	{"WITHOUT THE STYLUS", "", {"HOLD X, AND THE D-PAD GOES TO EVERY BUTTON", "AND SLIDER ON SCREEN. LEFT AND RIGHT MOVE A", "SLIDER. THE SOUND TAB WORKS WITHOUT X TOO."}, KEYS, "HOLD X=START|D-PAD=GO ANYWHERE|A=PRESS|B=DONE", NOWHERE, 0},
	{"SELECT AND COPY", "EDIT", {"DRAW A BOX WITH Y, THEN HOLD A: THE D-PAD", "MOVES WHAT IS INSIDE, AND X, Y AND B DO THE", "REST. B ALONE ENDS IT."}, KEYS, "Y + D-PAD=BOX|A + D-PAD=MOVE|A + X=COPY|A + Y=PASTE|A + B=DELETE|B=DONE", SELECTING, 0},
};
constexpr Entry MORE_[] = {
	{"MUSIC PLAYER", "TITLE SCREEN", {"SIT BACK AND LISTEN TO YOUR SONGS AND THE", "DEMOS. IT CAN REPEAT ONE SONG, OR GO", "THROUGH ALL OF THEM."}, KEYS, "START=PLAY, PAUSE|L R=OTHER SONG|Y=REPEAT", NOWHERE, 0},
	{"YOUR ARTIST NAME", "SETTINGS, OR MENU", {"IT SIGNS EVERY NEW SONG. CHANGE IT FOR ONE", "SONG WITH ARTIST IN THE MENU, OR FOR ALL", "NEW ONES IN SETTINGS."}, BIG, "", NOWHERE, S_PENCIL},
	{"SETTINGS", "TITLE SCREEN", {"FIVE THEMES, THE BLIPS ON BUTTONS, HEARING", "NOTES AS YOU EDIT, FOLLOWING THE SONG, AND", "MY TIPS ON THE TOP SCREEN."}, BIG, "", NOWHERE, S_GEAR},
	{"NEW VERSIONS", "SETTINGS, UPDATE", {"WHEN THERE IS A NEW VERSION, I'LL TELL YOU", "ON THE TITLE SCREEN. IT ARRIVES OVER WI-FI,", "BY ROCKET!"}, BIG, "", NOWHERE, S_WIFI},
};
constexpr Entry FIX_[] = {
	{"NO SOUND?", "", {"THE CONSOLE'S SOUND FILE HAS TO BE COPIED", "ONCE. PRESS L + DOWN + SELECT, THEN PICK", "MISCELLANEOUS, DUMP DSP FIRMWARE."}, KEYS, "L + DOWN + SELECT=ROSALINA MENU", NOWHERE, 0},
	{"NO SD CARD?", "", {"YOU CAN MAKE MUSIC WITHOUT ONE, BUT IT IS", "GONE WHEN YOU QUIT. SONGS ARE KEPT ON THE", "CARD IN /3DS/CHIPWAVE."}, BIG, "", NOWHERE, S_DISK},
	{"LOST YOUR WORK?", "", {"IF THE BATTERY DIES, I STILL HAVE A BACKUP.", "START CHIP WAVE AGAIN, AND I'LL ASK IF YOU", "WANT IT BACK."}, BIG, "", NOWHERE, S_UNDO},
	{"A TRACK IS SILENT?", "MIXER", {"SEE IF M OR S IS LIT IN THE MIXER. A CLOSED", "FILTER, OR EDIT PART IN THE SONG TAB, CAN", "ALSO SILENCE A TRACK."}, FADERS, "", MIX, 0},
	{"FRIEND CAN'T OPEN IT?", "", {"SONGS FROM A NEW VERSION DON'T OPEN IN AN", "OLDER ONE. ASK YOUR FRIEND TO UPDATE, IN", "SETTINGS."}, PATH, "SETTINGS>UPDATE", NOWHERE, 0},
};
#define TOPIC(name, icon, color, a, b, list) {name, icon, color, {a, b}, sizeof list / sizeof *list, list}
constexpr Topic TOPICS[] = { // the order is part of settings.txt, and so is the order of the entries
	TOPIC("START HERE", S_PLAY, pal::coral, "HOW IT ALL FITS TOGETHER: PLAYING, TEMPO,", "SWING, UNDO.", START),
	TOPIC("DRUMS", S_KICK, pal::peach, "BEATS, ROLLS, TIMING, KITS, AND THE BEAT", "GENERATOR.", DRUMS_),
	TOPIC("NOTES", S_LEAD, pal::lemon, "MELODIES, CHORDS, KEYS, SLIDES, AND THE", "CHORD GENERATOR.", NOTES_),
	TOPIC("SOUNDS", S_SAW, pal::mint, "INSTRUMENTS, WAVES, THE FILTER, PUMP AND", "WOBBLE.", SOUNDS_),
	TOPIC("MIXER", S_MIXER, pal::aqua, "VOLUME, LEFT AND RIGHT, ECHO, MUTE AND", "SOLO.", MIXER_),
	TOPIC("JAM", S_METRO, pal::lilac, "PLAY WITH YOUR HANDS, AND RECORD IT.", "", JAM_),
	TOPIC("PATTERNS", S_NEW, pal::pink, "THE PIECES YOUR SONG IS MADE OF.", "", PATTERNS_),
	TOPIC("SONG", S_SONG, pal::coral, "PUT THE PIECES IN ORDER, WITH FADES AND", "FILLS.", SONG_),
	TOPIC("SAVE+SHARE", S_SHARE, pal::peach, "YOUR SONGS, YOUR FRIENDS, AND YOUR", "COMPUTER.", SHARE_),
	TOPIC("BUTTONS", S_PENCIL, pal::lemon, "WHAT EVERY BUTTON DOES, PLACE BY PLACE.", "", BUTTONS_),
	TOPIC("MORE", S_PHONES, pal::mint, "THE MUSIC PLAYER, SETTINGS AND UPDATES.", "", MORE_),
	TOPIC("FIX IT", S_HELP, pal::aqua, "NO SOUND? NO SD CARD? SOMETHING MISSING?", "", FIX_),
};
constexpr int N = sizeof TOPICS / sizeof *TOPICS, ROWS = 6, FIX = N - 1;
int bitsOf(int v) { int n = 0; for (; v; v >>= 1) n += v & 1; return n; }
}

void App::openHelp() {
	static_assert(sizeof settings.learned / sizeof *settings.learned == N);
	helpTopic = -1;
	helpEntry = helpTime = scroll = 0;
	focus = 0;
	if (scene == Scene::Studio) focus = tab == Tab::Jam ? 5 : tab == Tab::Sound ? 3 : tab == Tab::Mixer ? 4 : tab == Tab::Song ? 7 : track == T_DRUMS ? 1 : 2; // what you are doing right now
	if (!audio::ok()) focus = FIX;
}
void App::helpOpen(int topic, int entry) {
	helpTopic = topic;
	helpEntry = entry;
	helpTime = 0;
	if (entry < scroll) scroll = entry;
	if (entry >= scroll + ROWS) scroll = entry - ROWS + 1;
	if (scroll > TOPICS[topic].count - ROWS) scroll = TOPICS[topic].count > ROWS ? TOPICS[topic].count - ROWS : 0;
	uint16_t& bits = settings.learned[topic];
	if (!(bits >> entry & 1)) { bits |= uint16_t(1 << entry); settingsWaiting = true; }
}
void App::helpTurn(int by) {
	const int to = helpEntry + by;
	if (to >= 0 && to < TOPICS[helpTopic].count) helpOpen(helpTopic, to);
	else if (by > 0) { scroll = 0; if (helpTopic + 1 < N) helpOpen(helpTopic + 1, 0); else { focus = 0; helpTopic = -1; } } // read it all!
	else if (helpTopic) helpOpen(helpTopic - 1, TOPICS[helpTopic - 1].count - 1);
}
void App::helpKeys(uint32_t down, int dx, int dy) {
	if (down & key::X) { startLesson(); return; }
	if (helpTopic < 0) {
		if (dx || dy) focus = (focus + dx + dy * 3 + N) % N;
		if (down & key::A) { scroll = 0; helpOpen(focus, 0); }
		return;
	}
	const int turn = dx + (down & key::R ? 1 : 0) - (down & key::L ? 1 : 0);
	if (down & key::A) {
		if (scene == Scene::Studio && TOPICS[helpTopic].entry[helpEntry].go) helpShow();
		else helpTurn(1);
	} else if (dy) helpTurn(dy);
	else if (turn) { scroll = 0; helpOpen((helpTopic + turn + N) % N, 0); }
}
void App::helpShow() {
	const Go go = TOPICS[helpTopic].entry[helpEntry].go;
	activate = false; // this press of A must not choose something on the page it opens
	menuOpen = false;
	if (go == DRUM_GRID || go == KITS_TAB || go == BEATS) selectTrack(T_DRUMS);
	else if (track == T_DRUMS && (go == ROLL || go == TONES || go == FILTERS || go == MOVES || go == KEYS_PAGE || go == CHORDS || go == PRESET_LIST)) selectTrack(go == CHORDS ? T_CHORDS : T_LEAD);
	jamStop();
	switch (go) {
	case TONES: case KITS_TAB: tab = Tab::Sound; soundView = TONE; break;
	case FILTERS: tab = Tab::Sound; soundView = FILTER; break;
	case MOVES: tab = Tab::Sound; soundView = MOVE; break;
	case MIX: tab = Tab::Mixer; break;
	case ::JAM: tab = Tab::Jam; break;
	case SONG: tab = Tab::Song; break;
	case PATTERNS: openMenu(Page::Patterns); break;
	case TIMING: openMenu(Page::Timing); break;
	case KEYS_PAGE: openMenu(Page::Key); break;
	case TRANSPOSE: openMenu(Page::Transpose); break;
	case BEATS: case CHORDS: tab = Tab::Edit; openGenerator(); break;
	case PRESET_LIST: adding = false; openMenu(Page::Instruments); break;
	case ADD_TRACK:
		if (proj.synths >= SYNTHS) { toast("ALL 8 INSTRUMENTS ARE HERE", pal::peach); break; }
		adding = true;
		openMenu(Page::Instruments);
		break;
	case PART: tab = Tab::Song; openMenu(Page::Part); break;
	case SHARING: openMenu(Page::Share); break;
	case SELECTING: tab = Tab::Edit; selStart(); break;
	default: tab = Tab::Edit; break;
	}
}

// ---------------------------------------------------------------- touch screen
void App::drawHelp() {
	const bool f = keysLast;
	char b[32];
	if (helpTopic < 0) {
		card(6, 5, 308, 26, pal::peach, pal::violet);
		textC(160, 11, "HELP", pal::ink, 2);
		for (int i = 0; i < N; i++) {
			const Topic& t = TOPICS[i];
			const int x = 6 + i % 3 * 104, y = 38 + i / 3 * 42, read = bitsOf(settings.learned[i] & ((1 << t.count) - 1));
			const bool hurt = i == FIX && !audio::ok() && ticks / 16 % 2;
			const bool hit = button(x, y, 100, 37, hurt ? pal::white : t.c, nullptr, -1, Normal, f && focus == i);
			const int sink = startedIn(x, y, 100, 37) ? 2 : 0;
			icon(t.icon, x + 15, y + 13 + sink, pal::ink);
			text(x + 27, y + 10 + sink, t.name, pal::ink);
			if (read == t.count) { icon(S_CHECK, x + 15, y + 28 + sink, pal::ink); text(x + 27, y + 25 + sink, "ALL READ", pal::inkSoft); }
			else for (int k = 0; k < t.count; k++) gfx::rect(x + 27 + k * 6, y + 26 + sink, 4, 4, settings.learned[i] >> k & 1 ? pal::ink : fade(pal::ink, 0.25f));
			if (hit) { focus = i; scroll = 0; helpOpen(i, 0); return; }
		}
		if (button(6, 208, 90, 25, pal::paper, "BACK")) closePage();
		if (button(102, 208, 212, 25, pal::lemon, "MAKE A SONG WITH BLIP (X)", S_LEAD)) startLesson();
		return;
	}
	const Topic& t = TOPICS[helpTopic];
	card(6, 5, 308, 26, t.c, pal::violet);
	textC(160, 11, t.name, pal::ink, 2);
	if (button(10, 7, 26, 18, pal::paper, "<")) { scroll = 0; helpOpen((helpTopic + N - 1) % N, 0); return; }
	if (button(284, 7, 26, 18, pal::paper, ">")) { scroll = 0; helpOpen((helpTopic + 1) % N, 0); return; }
	card(6, 38, 308, 162, pal::paper, pal::inkSoft);
	const bool more = t.count > ROWS;
	for (int i = scroll; i < t.count && i < scroll + ROWS; i++) {
		const int y = 43 + (i - scroll) * 26, w = more ? 272 : 296;
		const bool sel = i == helpEntry;
		const bool hit = button(12, y, w, 21, sel ? t.c : pal::white, nullptr, -1, sel ? Selected : Normal, f && sel);
		const int sink = startedIn(12, y, w, 21) ? 2 : 0;
		snprintf(b, sizeof b, "%d", i + 1);
		textC(26, y + 7 + sink, b, pal::inkSoft);
		text(40, y + 7 + sink, t.entry[i].name, pal::ink);
		if (settings.learned[helpTopic] >> i & 1) icon(S_CHECK, 12 + w - 14, y + 10.5f + sink, sel ? pal::ink : pal::lilac);
		if (hit && !sel) { helpOpen(helpTopic, i); return; }
	}
	if (more) scrollbar(291, 45, 17, 148, scroll, t.count, ROWS);
	if (button(6, 208, 80, 25, pal::paper, "TOPICS")) { closePage(); return; }
	const bool show = scene == Scene::Studio && t.entry[helpEntry].go;
	if (show && button(92, 208, 120, 25, pal::mint, "SHOW ME (A)", S_CHECK)) { helpShow(); return; }
	if (button(show ? 218 : 92, 208, show ? 96 : 222, 25, pal::aqua, "NEXT", S_NEXT)) helpTurn(1);
}

// ---------------------------------------------------------------- the pictures
static constexpr int PX = 14, PY = 38, PW = 372, PH = 70; // inside the dark panel

static void drawSteps(const char* show, int time) {
	int n = strcspn(show, "/"), rows = 1;
	for (const char* c = show; *c; c++) rows += *c == '/';
	const int pitch = (PW - 20) / n, x0 = PX + (PW - n * pitch) / 2, h = rows == 1 ? 26 : 18, y0 = PY + (PH - rows * (h + 4)) / 2, head = time / 8 % n;
	gfx::rect(x0 + head * pitch - 1, PY, pitch, PH, pal::inkSoft);
	static const Color colors[] = {pal::coral, pal::lemon, pal::aqua};
	for (int r = 0; r < rows; r++, show += n + 1)
		for (int s = 0; s < n; s++) {
			const char c = show[s];
			int x = x0 + s * pitch, w = pitch - 3;
			const int y = y0 + r * (h + 4);
			gfx::rect(x, y, w, h, s / 4 % 2 ? pal::inkSoft : pal::violet);
			gfx::rect(x + 1, y + 1, w - 2, h - 2, pal::inkDeep);
			if (c == '.') continue;
			x += c == '<' ? -4 : c == '>' ? 4 : 0;
			gfx::rect(x + 1, y + 1, w - 2, h - 2, s == head ? pal::white : colors[r % 3]);
			const int times = c >= '2' && c <= '4' ? c - '0' : 1, loud = c == 'o' ? 1 : c == 'X' ? 3 : 2;
			for (int k = 1; k < times; k++) gfx::rect(x + k * w / times, y + 1, 1, h - 2, pal::ink);
			if (times == 1) for (int k = 0; k < loud; k++) gfx::rect(x + 4 + k * 4, y + h - 6, 3, 3, pal::ink);
		}
}
static void drawNotes(const char* show, int time) {
	const int cell = PW / 16, x0 = PX + 2, row = 8, head = time / 8 % 16;
	for (int r = 0; r < 8; r++) gfx::rect(x0, PY + 3 + r * row + 7, cell * 16, 1, fade(pal::violet, 0.4f));
	for (int s = 0; s <= 16; s += 4) gfx::rect(x0 + s * cell, PY + 3, 1, 64, pal::inkSoft);
	gfx::rect(x0 + head * cell, PY + 3, cell, 64, pal::inkSoft);
	int lastX = 0, lastY = 0;
	while (*show) {
		int s = 0, r = 0, len = 1;
		const bool slide = *show == '/';
		if (sscanf(show + slide, "%d %d %d", &s, &r, &len) != 3) return;
		const int x = x0 + s * cell, y = PY + 3 + (7 - r) * row;
		if (slide) for (int k = 0; k < 8; k++) gfx::rect(lastX + (x - lastX) * k / 8, lastY + (y - lastY) * k / 8 + 2, 3, 3, pal::lemon);
		gfx::rect(x, y, len * cell - 2, 7, head >= s && head < s + len ? pal::white : slide ? pal::mint : pal::aqua);
		lastX = x + len * cell - 6;
		lastY = y;
		show += strcspn(show, ",");
		if (*show) show++;
	}
}
static void drawBoxes(const char* show, int time, bool parts) { // song parts, or a path to follow
	const char split = parts ? ' ' : '>';
	int count = 1, wide = 0;
	for (const char* c = show; *c; c++) count += *c == split;
	const int scale = parts || strlen(show) < 20 ? 2 : 1;
	wide = parts ? count * 46 : int(strlen(show) - count + 1) * 6 * scale + count * 16 + (count - 1) * 22;
	int x = 200 - wide / 2;
	const int now = time / (parts ? 24 : 40) % count;
	for (int i = 0; i < count; i++) {
		char b[24];
		const int len = strcspn(show, parts ? " " : ">"), w = parts ? 40 : len * 6 * scale + 16, y = PY + 17;
		snprintf(b, sizeof b, "%.*s", len, show);
		const Color c = parts ? patternColor(b[0] - '1') : i == now ? pal::lemon : pal::paper;
		blob(x, y, w, 36, 4, pal::inkSoft);
		blob(x + 2, y + 2, w - 4, 32, 3, parts && i == now ? pal::white : c);
		textC(x + w / 2.0f, y + 18 - 7 * scale / 2, b, pal::ink, scale);
		if (parts && i == now) gfx::rect(x + 6, y + 5, 28, 3, pal::coral);
		x += w + (parts ? 6 : 22);
		if (!parts && i + 1 < count) for (int k = 0; k < 6; k++) gfx::rect(x - 15 + k, y + 12 + k, 2, 12 - k * 2, i == now ? pal::lemon : pal::lilac);
		show += len + (show[len] != 0);
	}
}
static void drawKeyList(const char* show) {
	int count = 1, i = 0;
	for (const char* c = show; *c; c++) count += *c == '|';
	const int cols = count > 3 ? 2 : 1, rows = (count + cols - 1) / cols, line = rows > 2 ? 23 : 28, y0 = PY + (PH - rows * line) / 2;
	for (; *show; i++) {
		char cap[24], what[24];
		const int a = strcspn(show, "="), len = strcspn(show, "|"), x = cols == 2 ? PX + 8 + i % 2 * 186 : PX + 70, y = y0 + i / cols * line + (line - 18) / 2;
		snprintf(cap, sizeof cap, "%.*s", a, show);
		snprintf(what, sizeof what, "%.*s", len - a - 1, show + a + 1);
		const int w = textW(cap) + 16 < 30 ? 30 : textW(cap) + 16;
		blob(x, y + 2, w, 17, 4, pal::violet);
		blob(x, y, w, 17, 4, pal::paper);
		textC(x + w / 2.0f, y + 5, cap, pal::ink);
		text(x + w + 8, y + 5, what, pal::white);
		show += len + (show[len] != 0);
	}
}
static void drawCurve(char kind, int time) {
	const int cols = PW / 6, head = time / 2 % cols;
	for (int i = 0; i < cols; i++) {
		const float at = float(i) / cols;
		float v = 1;
		if (kind == 'p') { const float t = fmodf(at * 4, 1) / 0.8f; v = t < 1 ? 0.12f + 0.88f * t * t * (3 - 2 * t) : 1; }
		if (kind == 'w') v = 0.55f + 0.4f * cosf(at * 6 * 6.2832f);
		if (kind == 's') v = at < 0.5f ? 0.1f + at * 1.7f : 0.95f - (at - 0.5f) * 1.1f;
		if (kind == 'e') { const float t = at * 5; v = powf(0.62f, floorf(t)) * (fmodf(t, 1) < 0.45f ? 1 : 0.04f); }
		if (kind == 'f') v = at < 0.35f ? at / 0.35f : at > 0.65f ? (1 - at) / 0.35f : 1;
		if (kind == 'a') v = at < 0.15f ? at / 0.15f : at < 0.6f ? 1 - (at - 0.15f) * 0.8f : 0.64f * (1 - (at - 0.6f) / 0.4f);
		const int h = 3 + int(v * (PH - 14));
		gfx::rectV(PX + i * 6, PY + PH - 2 - h, 5, h, i == head ? pal::white : pal::mint, pal::violet);
		if (kind == 'p' && i % (cols / 4) == 0 && i / (cols / 4) < 4) blob(PX + i * 6, PY + 1, 7, 7, 2, pal::coral);
	}
	if (kind == 'a') {
		static const struct { int at; const char* s; } names[] = {{4, "ATTACK"}, {110, "PLUCK"}, {258, "RELEASE"}};
		for (auto& n : names) { gfx::rect(PX + n.at - 2, PY + PH - 14, textW(n.s) + 4, 11, pal::ink); text(PX + n.at, PY + PH - 12, n.s, pal::lemon); }
	}
}
static void drawSliders(int time) {
	static const Color colors[] = {pal::coral, pal::violet, pal::aqua, pal::mint, pal::peach, pal::pink, pal::lemon};
	for (int i = 0; i < 7; i++) {
		const int x = PX + 32 + i * 48, y = PY + PH / 2 - int(sinf(time * 0.03f + i * 0.9f) * 22);
		gfx::rect(x, PY + 4, 5, PH - 8, pal::inkSoft);
		gfx::rect(x, y, 5, PY + PH - 4 - y, colors[i]);
		blob(x - 9, y - 6, 23, 12, 3, pal::paper);
		gfx::rect(x - 5, y - 1, 15, 2, pal::ink);
	}
}
static void drawSwing(int time) { // evenly above, leaning below
	static const char* const names[] = {"EVEN", "SWING"};
	const float at = fmodf(time / 64.0f, 1) * 8;
	for (int r = 0; r < 2; r++) {
		const int y = PY + 9 + r * 32;
		text(PX + 4, y + 7, names[r], pal::lilac);
		for (int i = 0; i < 8; i++) {
			const float place = i + (r && i % 2 ? 0.33f : 0);
			const bool on = at >= place && at < place + 0.6f;
			blob(PX + 50 + place * 39, y - (on ? 2 : 0), 22, 20, 3, on ? pal::white : i % 2 ? pal::aqua : pal::coral);
		}
	}
}

// ---------------------------------------------------------------- top screen
void App::drawHelpTop() {
	helpTime++;
	const bool list = helpTopic < 0;
	const Topic& t = TOPICS[list ? focus < N ? focus : 0 : helpTopic];
	backdrop(400);
	card(6, 4, 388, 24, t.c, pal::violet);
	blob(8, 37, 388, 78, 5, pal::violet);
	blob(6, 34, 388, 78, 5, pal::ink);
	const char *big, *line[3];
	if (list) {
		int read = 0, all = 0;
		for (int i = 0; i < N; i++) { all += TOPICS[i].count; read += bitsOf(settings.learned[i] & ((1 << TOPICS[i].count) - 1)); }
		textC(200, 12, "THE BOOK OF CHIP WAVE", pal::ink);
		char b[40];
		snprintf(b, sizeof b, read == all ? "YOU KNOW IT ALL. WOW!" : "%d OF %d PAGES READ", read, all);
		textC(200, 48, b, pal::white, 2);
		blob(48, 76, 304, 18, 4, pal::inkSoft);
		blob(50, 78, 300, 14, 3, pal::inkDeep);
		if (read) gfx::rectH(52, 80, 296 * read / all, 10, pal::coral, pal::lemon);
		big = keysLast ? t.name : "WHAT'S THAT FOR?";
		line[0] = keysLast ? t.about[0] : "TAP WHAT YOU WANT TO KNOW MORE ABOUT.";
		line[1] = keysLast ? t.about[1] : "THE PICTURES AND WORDS SHOW UP HERE.";
		line[2] = keysLast ? "" : "NEW? MAKE A SONG WITH ME FIRST!";
	} else {
		const Entry& e = t.entry[helpEntry];
		text(18, 12, t.name, pal::ink);
		if (e.where[0]) { // how to get there
			const int w = textW(e.where) + 12, x = 388 - w;
			blob(x, 8, w, 15, 3, pal::paper);
			text(x + 6, 12, e.where, pal::ink);
		}
		switch (e.pic) {
		case STEPS: drawSteps(e.show, helpTime); break;
		case NOTES: drawNotes(e.show, helpTime); break;
		case PARTS: drawBoxes(e.show, helpTime, true); break;
		case PATH: drawBoxes(e.show, helpTime, false); break;
		case KEYS: drawKeyList(e.show); break;
		case CURVE: drawCurve(e.show[0], helpTime); break;
		case FADERS: drawSliders(helpTime); break;
		case SWING: drawSwing(helpTime); break;
		case WAVES:
			for (int i = 0; i < WAVE_COUNT; i++) {
				const int x = PX + 48 + i % 4 * 92, y = PY + 11 + i / 4 * 34;
				const bool on = helpTime / 40 % WAVE_COUNT == i;
				icon(Spr(S_SQUARE + i), x, y, on ? pal::lemon : pal::aqua, 2);
				textC(x, y + 11, WAVE_NAME[i], on ? pal::white : pal::lilac);
			}
			break;
		case BIG: {
			const int hop = abs(helpTime / 3 % 16 - 8) / 2;
			blob(166, PY + 1 + hop / 2, 68, 62, 6, t.c);
			icon(Spr(e.icon), 200, PY + 32 + hop / 2, pal::ink, 4);
			break;
		}
		}
		big = e.name;
		for (int i = 0; i < 3; i++) line[i] = e.line[i];
	}
	const bool hop = ticks % 64 < 32;
	scenery::chip(20, 152 - (hop ? 3 : 0), 4, hop, ticks % 220 < 8);
	card(112, 120, 280, 112, pal::paper, pal::violet, 6);
	gfx::rect(106, 176, 7, 6, pal::ink); // points at Blip
	gfx::rect(108, 178, 6, 2, pal::paper);
	textShadow(124, 131, big, pal::ink, pal::pink, 2);
	for (int i = 0; i < 3; i++) text(124, 158 + i * 16, line[i], pal::ink);
	if (!list) { // where in the topic we are
		for (int i = 0; i < t.count; i++) blob(124 + i * 16, 212, 12, 9, 2, i == helpEntry ? pal::coral : settings.learned[helpTopic] >> i & 1 ? pal::lilac : pal::mist);
		if (toastTime) return;
	}
}
