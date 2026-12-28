// Chip Wave: a pocket chiptune studio for Nintendo 3DS.
#include "platform/audio.h"
#include "platform/updater.h"
#include "platform/wireless.h"
#include "ui/app.h"
#include <3ds.h>

static_assert(key::A == KEY_A && key::B == KEY_B && key::X == KEY_X && key::Y == KEY_Y && key::L == KEY_L && key::R == KEY_R);
static_assert(key::Start == KEY_START && key::Select == KEY_SELECT && key::Up == KEY_DUP && key::Down == KEY_DDOWN);
static_assert(key::ZL == KEY_ZL && key::ZR == KEY_ZR && key::Left == KEY_DLEFT && key::Right == KEY_DRIGHT && key::PadUp == uint32_t(KEY_CPAD_UP) && key::PadDown == uint32_t(KEY_CPAD_DOWN));
static_assert(key::PadLeft == uint32_t(KEY_CPAD_LEFT) && key::PadRight == uint32_t(KEY_CPAD_RIGHT));

static bool askName(char* name, int size, const char* hint, bool optional) {
	static SwkbdState kb; // large, keep it off the stack
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, NAME_LEN);
	swkbdSetInitialText(&kb, name);
	swkbdSetHintText(&kb, hint);
	swkbdSetValidation(&kb, optional ? SWKBD_ANYTHING : SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	char typed[NAME_LEN * 3 + 1] = ""; // UTF-8 may need up to 3 bytes per character
	if (swkbdInputText(&kb, typed, sizeof typed) != SWKBD_BUTTON_CONFIRM) return false;
	int n = 0;
	for (const char* c = typed; *c && n < size - 1; c++)
		if (*c >= 32 && *c < 127) name[n++] = *c;
	name[n] = 0;
	return true;
}

int main(int argc, char** argv) {
	gfxInitDefault();
	osSetSpeedupEnable(true); // no effect on original models, which are fast enough
	if (!gfx::init()) {
		gfx::shutdown();
		gfxExit();
		return 1;
	}
	updater::init(argc, argv);
	audio::init(); // on failure the UI explains how to fix it
	hidSetRepeatParameters(18, 5);

	static App app;
	app.askName = askName;
	app.start();

	bool alive = true;
	while (alive && aptMainLoop()) {
		hidScanInput();
		Input in;
		in.down = hidKeysDown();
		in.held = hidKeysHeld();
		in.repeat = hidKeysDownRepeat();
		in.touching = in.held & KEY_TOUCH;
		touchPosition t;
		hidTouchRead(&t);
		in.tx = t.px;
		in.ty = t.py;
		circlePosition c;
		hidCircleRead(&c);
		in.cx = c.dx < -154 ? -1 : c.dx > 154 ? 1 : c.dx / 154.0f;

		app.update(in);
		gfx::begin();
		gfx::target(gfx::Top, pal::mist);
		app.drawTop();
		gfx::target(gfx::Bottom, pal::mist);
		app.drawBottom();
		gfx::end();
		alive = app.afterFrame();
	}

	app.quit();
	wireless::shutdown();
	updater::shutdown();
	audio::shutdown();
	gfx::shutdown();
	gfxExit();
	if (app.restart) updater::prepareRestart();
	return 0;
}
