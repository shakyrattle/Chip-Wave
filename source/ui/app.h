#pragma once
#include <cstdio>
#include <cstdlib>
#include "../core/engine.h"
#include "../core/generate.h"
#include "../core/export.h"
#include "../core/update.h"
#include "../platform/storage.h"
#include "../platform/wireless.h"
#include "version.h"
#include "widgets.h"

constexpr int ROLL_ROWS = 14; // piano roll rows on screen
constexpr const char* DEVELOPER = "SHAKY RATTLE TEAM";

constexpr Color TRACK_COLOR[TRACKS] = {pal::coral, pal::violet, pal::aqua, pal::mint, pal::peach,
	pal::pink, pal::lemon, rgb(0x9CBCFF), rgb(0xC8E48C)};
constexpr Color DRUM_COLOR[DRUMS] = {pal::coral, pal::lemon, pal::peach, pal::mint, pal::aqua, pal::violet, pal::pink, pal::lilac,
	pal::lemon, pal::aqua, pal::peach, pal::mint};
constexpr const char* DRUM_NAME[DRUMS] = {"KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "TOM", "BELL", "CRASH", "RIM", "SHAKER", "RIDE", "ZAP"};
// How the rows are arranged on screen: relatives together, whatever order the file uses.
constexpr uint8_t DRUM_ROWS[DRUMS] = {KICK, SNARE, RIM, CLAP, HAT, OPEN_HAT, SHAKER, TOM, BELL, RIDE, CRASH, ZAP};
constexpr int drumLine(int d) { int i = 0; while (DRUM_ROWS[i] != d) i++; return i; }
constexpr const char* WAVE_NAME[WAVE_COUNT] = {"SQUARE", "TRIANGLE", "SAW", "NOISE", "PULSE", "SOFT", "THIN", "ORGAN"};
constexpr Color patternColor(int i) {
	constexpr Color c[] = {pal::pink, pal::lemon, pal::mint, pal::aqua, pal::peach, pal::lilac};
	return c[i % 6];
}

enum class Scene { Splash, Welcome, Title, Studio, Player, Settings, Link, Update, Rescue };
enum class Tab { Jam, Edit, Sound, Mixer, Song };
enum class Page { Main, Load, Help, Confirm, Patterns, Timing, Key, Instruments, Generate, Transpose, Share, Export, Details, Part, Vary }; // overlay pages
enum class Ask { NewUnsaved, LoadUnsaved, TitleUnsaved, Overwrite, DeletePattern, DeleteFile, RemoveTrack, OpenGift, LessonUnsaved, DeleteSound };
enum class Todo { None, Rename, Artist, DefaultArtist, Save, Overwrite, OpenList, Load, Continue, NewProject, Title, OpenPlayer, PlayTrack, SaveSettings, DeleteFile, ExportWav, ExportMidi, KeepGift, Pick, RenamePick, ArtistPick, Relist, Lesson, Rescue, Restart, SaveSound, Quit };
// The guided first song, one step after the other.
enum class Lesson { Off, Kick, Play, Snare, Hats, Hold, Roll, ChordTab, Chords, LeadTab, Melody, Patterns, Copy, DrumTab, Gen, Style, Keep, SongTab, Pick, Parts, PlaySong, Finale };
struct Box { int x, y, w, h; };
enum class Stamp { Note, Major, Minor, Seventh, Count };

struct Settings {
	int theme = 0, sounds = 1, preview = 1, follow = 1, tips = 1;
	char artist[NAME_LEN + 1] = ""; // signs new projects
	bool asked = false;             // Blip has asked for it
	uint16_t learned[12] = {};      // the help pages that were read, a bit each, by topic
	int updates = 1, lookedOn = 0;  // look for new versions daily; the day of the last look
	char news[update::VERSION_LEN + 1] = ""; // a newer version that was found
};

void tidyName(const char* from, char (&to)[NAME_LEN + 1]); // only what the pixel font can show, trimmed

struct MySound { char name[LABEL_LEN + 1]; SynthSound sound; Filter filter; };

class App {
public:
	// System keyboard, set by the platform. False = cancelled; `optional` allows an empty answer.
	bool (*askName)(char* name, int size, const char* hint, bool optional) = nullptr;

	void start();
	void update(const Input& in);
	void drawTop();
	void drawBottom();     // also handles touch
	bool afterFrame();     // slow work outside the render frame; false = quit

	bool restart = false;  // after quitting: a new version is in place
	void quit(); // the app is closing, for whatever reason

private:
	// --- studio.cpp: bottom screen of the studio
	void drawStudio();
	void drawHeader();
	void drawTracks();
	void drawDrums();
	void drawRoll();
	void drawTools();
	void drawSound();
	void drawScaleKeys();
	// --- filter.cpp: the filter, drawn sweeps, drum kits, your own sounds, and what the song does with each part
	void drawFilter();
	void drawSweep();
	void sweepShape(int kind); // rise, fall, wave, clear
	void sweepLive(float cx);
	void sweepRest();
	void pickKit(int k);
	void loadSounds();
	bool writeSounds();
	void saveSound(const char* name);
	void pickSound(int i);
	void drawPart();
	void partKeys(uint32_t down, int dx, int dy);
	void partToggle(int what);
	void partTurn(int by);
	void soundMoved();
	static bool knob(int x, int y, int w, const char* name, uint8_t& p, Color c, int def);
	void drawMixer();
	void drawSong();
	void studioKeys(uint32_t down, uint32_t repeat, uint32_t held);
	// --- select.cpp: many notes at once, variations, and walking over the screen with the buttons
	enum class Sel { None, Box, Move };
	struct Bunch { bool drums = false; int count = 0; Note item[DRUMS * MAX_STEPS]; };
	const char* selNames(int n) const;
	int selRow() const;
	void selStart();
	void selStop();
	void selClear();
	void selSettle();
	void selCheck();
	bool isChosen(const Note& n) const;
	void selBox(int s0, int r0, int s1, int r1);
	void selAll();
	void selLift(int s, int row, bool keys);
	void selPlace(int ds, int dp);
	void selDrop();
	void selTouch(int s, int row);
	void selDrag(int s, int row);
	bool selHand(uint32_t down, uint32_t held, int dx, int dy);
	void selCopy();
	void selPaste();
	void selDelete();
	void drawSelTools();
	static void drawSelBox(int x, int y, int w, int h);
	void openVary();
	void vary();
	void varyKeys(uint32_t down, int dx);
	void drawVary();
	void holdX(Input& in);
	void seedSound();
	// --- monitor.cpp: top screen of the studio
	void drawMonitor();
	void drawScope(int x, int y, int w, int h, int cols);
	void drawOverview(int x, int y, int w, int h);
	const char* hint(char* buf, int size);
	// --- title.cpp: everything outside the studio
	void drawSplashBottom();
	void drawTitleTop();
	void drawTitleBottom();
	void titleKeys(uint32_t down, uint32_t repeat);
	void drawPlayerTop();
	void drawPlayerBottom();
	void playerKeys(uint32_t down, uint32_t repeat);
	void updatePlayer();
	void toggleRepeat();
	void playTrack(int i);
	void drawWelcomeTop();
	void drawWelcome();
	void welcomeKeys(uint32_t down);
	void endWelcome();
	void drawSettings();
	void settingsKeys(uint32_t down, uint32_t repeat);
	void changeSetting(int i);
	// --- share.cpp: export, and song transfer between two consoles
	enum class Export { Idle, Running, Finished, Failed };
	enum class Show { Look, Meet, Ready, Fly, Win, Oops };
	void drawLinkTop();
	void drawLinkBottom();
	// --- exporting.cpp
	void drawShare();
	void drawExport();
	void drawExportTop();
	void writeMidi();
	const Pattern* songStep(int step, int& at);
	void beginExport(bool asWav);
	void pumpExport(); // renders a little more, once per frame
	void endExport(bool ok);
	void startLink(bool send);
	void leaveLink();
	void linkShow(Show s);
	void updateLink();
	void linkKeys(uint32_t down, uint32_t repeat);
	void launchSong();
	void keepGift();
	void openGift();
	void chirp(int pitch);
	// --- projects.cpp: the shelf, and the song picked from it
	Project& subject() { return picked ? spare : proj; } // what is exported or sent
	int shelfOf(int item) const;
	int shelfCount(int s) const;
	int shelfItem(int s, int k) const;
	void showItem(int item);
	void keepFocus();
	void turnShelf(int s);
	void relist(const char* file = nullptr);
	bool openInStudio(const char* file) const;
	void pickSong();
	void keepPick();
	void renamePick();
	void listenPick();
	void hushPick();
	void doPick(int what);
	void shelfKeys(uint32_t down, int dx, int dy);
	void detailKeys(uint32_t down, int dx, int dy);
	void drawShelf();
	void drawDetails();
	void drawShelfTop();
	// --- upgrade.cpp: new versions
	enum class Trip { Look, Same, Found, Fly, Land, Oops };
	void updateNews();     // every frame: the quiet daily look
	void openUpdate();
	void leaveUpdate();
	void tripShow(Trip t);
	void takeOff();
	void playBar(int i);
	void updateTrip();
	void tripKeys(uint32_t down);
	void drawUpdateTop();
	void drawUpdateBottom();
	bool writeSettings();
	// --- jam.cpp: playing and recording live
	struct Finger { bool on; uint8_t what, level; bool slide; int start; };          // start: in steps, or -1 when not recorded
	struct Take { int start, len; uint8_t what, level; bool slide, drum; }; // played, but not in the pattern yet
	float jamTime();
	int jamPlace(float t, int what);
	void jamLearn(float t);
	void jamTouch();
	void followTake();
	void jamRecord();
	void jamStop();
	void jamSettle();
	void jamForget();
	void jamWrite(const Take& t);
	void jamKeep(Finger& f);
	void jamDown(Finger& f, int what, int loud, bool slide);
	void jamUp(Finger& f);
	void updateJam();
	void jamPiano(int (&white)[10], int (&black)[10]);
	void jamOctave(int by);
	void jamKeys(uint32_t down, uint32_t held);
	void drawJam();
	void drawCountIn();
	// --- lesson.cpp: the first song, with Blip
	void startLesson(); // asks first if there is unsaved work (menu.cpp)
	void beginLesson();
	void endLesson();
	void skipLesson();
	void lessonGo(Lesson l);
	bool lessonPage() const { return lesson == Lesson::Copy || lesson == Lesson::Style || lesson == Lesson::Keep; } // steps on an overlay page
	int lessonSpots(Box (&spot)[8]);
	Box lessonLight();
	bool lessonDone();
	void lessonInput(Input& i);
	void updateLesson();
	void drawLessonBar();
	void drawLesson();
	void drawFinale();
	void drawCoach();
	Box drumCell(int drum, int step) const;         // where things are on screen (studio.cpp)
	Box rollCell(int pitch, int step, int len) const;
	// --- rescue.cpp: keeping unsaved work safe
	enum class Rescue { Ask, Open, Drop };
	bool inProject() const;
	void keepSafe();
	void dropBackup();
	bool findRescue();
	void updateRescue();
	void rescueKeys(uint32_t down);
	void drawRescueTop();
	void drawRescueBottom();
	// --- help.cpp: a book about everything, read on the top screen and turned on the touch screen
	void openHelp();
	void helpKeys(uint32_t down, int dx, int dy);
	void helpOpen(int topic, int entry);
	void helpTurn(int by);  // the next or the previous page, across topics
	void helpShow();        // closes the book at the place it was talking about
	void drawHelp();
	void drawHelpTop();
	// --- menu.cpp: overlay pages
	void menuKeys(uint32_t down, uint32_t repeat);
	void drawMenu();
	void drawPatterns();
	void drawTiming();
	void drawKey();
	void drawInstruments();
	// Generators write straight into the pattern, so they are heard in place; genBase brings the original back.
	void openGenerator();
	void regenerate();
	void rollDice();
	void listen();
	void closeGenerator(bool keep);
	void drawGenerator();
	void playChord(int i);
	void rerollChord(int i);
	void generatorKeys(uint32_t down, int dx, int dy);
	void setMeter(int m);
	void setKey(int root, int scale);
	void drawTranspose();
	void setTranspose(int by);
	void shiftOctave(int dir);
	void pickPreset(int p, const MySound* own = nullptr);
	void removeTrack();
	void openMenu(Page p);
	void closePage(); // back to the menu, or out if the page was opened from the title
	void ask(Ask a);
	void answer(bool yes);
	int songList(int y, int rows, int current); // returns a tapped/activated row or -1
	void moveList(int dx, int dy, int rows);
	bool isDemo(int i) const { return i >= fileCount; } // your own songs come first
	const char* listName(int i) const { return isDemo(i) ? DEMO_NAME[i - fileCount] : files[i].name; }
	int listCount() const { return DEMOS + fileCount; }

	// --- app.cpp: editing
	Pattern& pat() { return proj.patterns[view]; }
	NoteList& roll() { return pat().synth[track - 1]; }
	int& pitch() { return pitchOf[track - 1]; }
	int& low() { return lowOf[track - 1]; }
	int bar() const { return proj.barSteps(); }
	const char* trackName(int t); // "LEAD", or "LEAD 2" when there are several
	// The piano roll's rows, lowest first: every pitch, or only the key's when folded.
	void buildRows();
	int rowOf(int pitch) const;   // first row at or above this pitch
	int bottomRow() const;
	void scrollRoll(int row);
	void showPitch();
	bool touched() { sinceEdit = 0; return unkept = dirty = true; } // unsaved, and not in the backup either
	void editedHead();    // call AFTER changing a setting, in the same frame: undo goes back to how the frame began
	void editPattern();   // call BEFORE changing the pattern: takes the undo snapshot
	void undo();
	void redo();
	struct Snapshot;
	Snapshot& newSnapshot();
	void remember(int pattern, const Pattern& before); // a step undo can go back to
	enum { ONCE = 1000 };  // tags from here on: once per visit of a page, however often it changes
	void rememberAll(int tag); // call BEFORE changing several patterns or the number of tracks. The same tag soon again is the same step, unless it is 0
	void dropSnapshot();   // the newest one turned out to change nothing
	int headChange(const ProjectHead& a, const ProjectHead& b) const; // where the first difference is, -1 = none (the names don't count)
	const char* changeName(int at) const;
	void swapHistory(bool back);
	void forgetHistory();
	void flush();         // sends edits to the audio thread
	void setDrum(int d, int s, int hit);
	void openHit();       // rolls and timing for the step under the cursor
	Box hitBox() const;   // where its pop-up is
	void drawHit();
	void setHit(int times, int when);
	bool hitKeys(uint32_t down, int dx, int dy);
	void drawMove();
	void hearDrum(int d);
	void hearNote(int p);
	bool quiet() const { return now.state != Play::Playing && settings.preview; }
	void selectPattern(int p);
	void selectTrack(int t);
	void selectStep(int s);
	void addPattern(bool copy);
	void addBar();
	void setLevel(int l);
	void toggleSlide();
	void clampView();
	void frameNotes();
	void setBpm(int bpm);
	void playPause();
	void stop() { audioStop(); }
	void audioStop();
	void playSongFrom(int slot);
	void toggleMetronome();
	void setSongMode(bool song);
	void adopt();         // spare -> proj, fresh editing state
	void enterStudio();
	void toast(const char* msg, Color c);
	void report(FileResult r, const char* success);
	void backdrop(int w);
	bool typeName(char (&name)[NAME_LEN + 1], const char* hint, bool optional); // true = confirmed

	// note dragging, shared by touch and buttons
	enum class Grab { None, Fresh, Move, Resize };
	void grab(Grab g, int step, int pitch, bool keys);
	void drag(int dStep, int dPitch, int dLen);
	void drop();
	struct {
		Grab mode = Grab::None;
		bool keys = false, moved = false;
		int step = 0, pitch = 0;       // where it was grabbed
		int dStep = 0, dPitch = 0, dLen = 0;
		int count = 0;
		Note notes[4];
		NoteList base;                 // the track without the grabbed notes
	} held;

	Project proj, spare;
	bool dirty = false, headDirty = false, allDirty = false, patDirty = false;
	char savedAs[NAME_LEN + 1] = ""; // file this project came from, "" if none
	Settings settings;

	Scene scene = Scene::Splash;
	int sceneTime = 0;
	float intro = 1;

	// studio
	Tab tab = Tab::Edit;
	int track = T_DRUMS, view = 0, step = 0, drumRow = KICK;
	int pitchOf[SYNTHS] = {}, lowOf[SYNTHS] = {};
	uint8_t rows[NOTE_MAX - NOTE_MIN + 1] = {};
	int rowCount = 0;
	enum View { TONE, FILTER, MOVE };
	int soundView = TONE;     // which part of the sound the SOUND tab shows
	int sweepAt = -1, sweepTo = 0, waves = 0; // the last step drawn and its value; how fast the ready-made wave is
	int liveTrack = -1, liveSent = -1, liveStep = -1; // a sweep played with the Circle Pad
	int rollLeft = 0, rollWait = 0; uint8_t rollLast = 0; // lets you hear the roll just chosen
	int kitBeat = 0;          // a few hits to introduce a new kit
	static constexpr int SOUNDS = 16;
	MySound sounds[SOUNDS] = {};
	int soundCount = 0, soundAt = 0;
	bool bank = false, erasing = false; // the instrument page shows your own sounds; tapping one deletes it
	bool adding = false;      // the instrument page adds a track instead of changing one
	int moved = 0, movedRoot = 0; // the transpose page: semitones so far, and the root it opened with
	uint32_t jumped = 0;
	bool meterBase = false;   // `spare` holds the patterns from before the first meter change
	bool sliding = false; // new notes slide in from the one before
	int level = LEVEL_MID, lastLen = 2;
	Stamp stamp = Stamp::Note;
	bool songMode = false, metronome = false;
	int songCursor = 0, songScroll = 0;
	int songPress = -1, songHold = 0, songDrag = -1, pressX = 0, pressY = 0; // a part being held, then carried
	ChordGen chordGen;
	DrumGen drumGen;
	Pattern genBase;
	bool genPlaying = false, keyFromGen = false; // the Key page returns to the generator
	int genBars = 1;
	int paint = -1, paintRow = 0;
	int hitHold = -1;         // frames a drum step has been held, -1 = not any more
	uint32_t eraseTick = 0;    // a filled step being touched: it goes when it is let go of, unless it was held
	bool hitOpen = false;     // the pop-up for the step under the cursor
	int hitRow = 0;
	int keyHold = -1;         // the same for the A button
	bool keyErase = false;
	bool scrollKeys = false;
	int scrollFrom = 0, scrollY = 0, soundingKey = -1;
	int idle = 0; // frames since the last edit or cursor move, so "follow" stays polite
	bool keysLast = true;

	static constexpr int UNDO = 24;
	static constexpr int WHOLES = 4; // changes to everything at once are big, so only a few are kept
	struct Snapshot { enum Kind : uint8_t { Notes, Head, All } kind; int8_t whole; int16_t pattern; ProjectHead head; Pattern data; };
	Snapshot history[UNDO];
	Project wholes[WHOLES];
	ProjectHead rest;      // the settings as this frame found them
	int restView = 0;
	bool restStale = true;
	uint32_t snapTick = ~0u, headTick = 0, touchId = 0, headTouch = 0; // when the last snapshot and the last change of a setting were made
	int headAt = -1, allTag = -1, visit = 0;
	int historyTop = 0, historyCount = 0, redoCount = 0; // undone steps wait above the top
	bool touching = false;
	bool gesture = false; // one snapshot per touch or button press

	// selecting
	bool selecting = false;
	Sel selMode = Sel::None;
	bool selKeys = false;     // the buttons are doing it
	int selS = 0, selR = 0, selS1 = 0, selR1 = 0; // where it was picked up, or the box, in steps and rows
	int selDs = 0, selDp = 0; // moved so far
	int selView = 0, selTrack = 0;
	int boxing = 0;           // Y is held: 1 = nothing yet, 2 = drawing a box
	bool selHit[DRUMS][MAX_STEPS] = {};
	Bunch chosen, lifted, clip; // the clip outlives patterns, tracks and projects
	Pattern liftBase;         // the pattern without what is being carried
	Variation variation;
	bool walk = false, soundWalk = false; // the D-Pad goes from button to button; the SOUND tab always works that way
	int walkWhere = 0, xHold = -1, stripX = 6;

	// what is sounding
	BlockInfo now;
	uint8_t seenDrums[DRUMS] = {};
	float flash[DRUMS] = {}, meter[TRACKS] = {};
	float bounce = 0;
	int8_t ghost[100] = {};

	// overlay
	bool menuOpen = false;
	float menuAnim = 0;
	Page page = Page::Main, askFrom = Page::Main;
	Ask asking = Ask::NewUnsaved;
	int focus = 0, scroll = 0;
	int helpTopic = -1, helpEntry = 0, helpTime = 0; // -1 = the list of topics
	bool activate = false;
	bool fromMenu = false;    // this page was opened from the project menu, so BACK returns there
	storage::Entry files[storage::LIST_MAX];
	int fileCount = 0;
	int loadIndex = 0;
	int shelf = 0;            // my songs, received, demos
	bool picked = false;      // `spare` holds the song from the shelf that the pop-up is about
	bool pickDirty = false, listening = false; // changed but not written yet; playing it
	int pickTime = 0;
	bool cardOk = true;
	char lastFile[NAME_LEN + 1] = "";
	Todo todo = Todo::None;

	// sharing
	WavExport wav;
	FILE* exportFile = nullptr;
	const char* exportExt = "";
	Export exportState = Export::Idle;
	static constexpr int HILLS = 100;
	uint8_t exportWave[HILLS] = {}; // how loud the song is, start to end, as it is recorded
	int exportTime = 0, exportHop = 0;
	float exportUp = 0, exportY = 0; // progress as shown
	bool exportFull = false;         // all rendered; the show may still be running
	bool linkFromShelf = false;
	Transfer transfer;
	Show show = Show::Look;
	Scene linkBack = Scene::Title;
	bool linkSend = false;
	int showTime = 0;
	float showUp = 0, cartY = 0; // progress as shown, and how far the cartridge has been pushed
	wireless::Host foundHosts[wireless::HOSTS];
	int foundCount = 0;
	const char* oops = "";

	// jamming
	static constexpr int TAKES = 32;
	Finger fingers[1 + DRUMS] = {}; // the touch screen, then the buttons
	Take takes[TAKES];
	int takeCount = 0;
	bool recording = false, jamClick = true, jamSlide = false, jamQuick = false, jamSwept = false;
	float jamFeel = 10;               // how early this player taps, in ms
	static constexpr int HITS = 16;
	struct { float at, perMs; } hits[HITS] = {}; // the latest, by their place in a pair of steps
	int hitCount = 0;
	float jamMiss = 0, jamLastAt = 0; // how early the last note was, and when, in steps
	int jamLastLine = -1, jamLastWhat = -1;
	int jamGrid = 0;                // 16ths, 8ths, quarters
	int jamWait = 0, jamLoops = 0, jamSeen = 0, jamPass = -1, jamTaken = 0;

	// the first song
	Lesson lesson = Lesson::Off;
	enum class Tap { None, Spot, Swipe, Free, Dead } lessonTouch = Tap::None; // what the stylus is doing
	int lessonTime = 0, lessonWait = 0; // since this step began; the cheer after it
	int tapX = 0, tapY = 0;
	int robot = 0, robotLen = 0, robotX = 0, robotTo = 0, robotY = 0; // a tap made by the A button
	bool poked = false;

	// rescuing
	Rescue rescue = Rescue::Ask;
	int rescueTime = 0, sinceEdit = 0, sinceKept = 0, backupWait = 0;
	bool unkept = false, sure = false, rescueReady = false;
	char rescueFrom[NAME_LEN + 1] = "";

	// updating
	Trip trip = Trip::Look;
	Scene tripBack = Scene::Title;
	int tripTime = 0, party = 0;
	float tripUp = 0;          // progress as shown
	uint8_t barHit[8] = {};    // the xylophone, still ringing
	bool looked = false, watching = false; // looked since the start; an answer is awaited
	bool justUpdated = false, settingsWaiting = false;

	// title, settings, player
	int titleFocus = 0, setFocus = 0;
	int playing = -1, wanted = -1, gap = 0;
	bool repeatOne = false;
	uint8_t seenFinished = 0;

	char toastMsg[48] = "";
	Color toastColor = 0;
	int toastTime = 0;
};
