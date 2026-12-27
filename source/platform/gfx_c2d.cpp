// citro2d backend for ui/gfx.h
#include "../ui/gfx.h"
#include <citro2d.h>
#include <cmath>
#include <cstdlib>

static C3D_RenderTarget* targets[2];
static C3D_Tex atlas;
static bool haveAtlas = false;
static float ox, oy;

namespace gfx {
static bool uploadAtlas() {
	uint32_t* art = static_cast<uint32_t*>(malloc(ATLAS_W * ATLAS_H * 4));
	if (!art) return false;
	if (!C3D_TexInit(&atlas, ATLAS_W, ATLAS_H, GPU_RGBA8)) { free(art); return false; }
	haveAtlas = true;
	artBuild(art);
	// The GPU wants 8x8 tiles in Morton order, with bytes stored as A,B,G,R.
	uint32_t* dst = static_cast<uint32_t*>(atlas.data);
	for (int y = 0; y < ATLAS_H; y++)
		for (int x = 0; x < ATLAS_W; x++) {
			int tile = (y >> 3) * (ATLAS_W >> 3) + (x >> 3);
			int m = (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
			dst[tile * 64 + m] = __builtin_bswap32(art[y * ATLAS_W + x]);
		}
	free(art);
	C3D_TexFlush(&atlas);
	C3D_TexSetFilter(&atlas, GPU_NEAREST, GPU_NEAREST); // crisp pixels
	return true;
}

bool init() {
	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
	if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) return false;
	C2D_Prepare();
	targets[Top] = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	targets[Bottom] = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	return targets[Top] && targets[Bottom] && uploadAtlas();
}
void shutdown() {
	if (haveAtlas) C3D_TexDelete(&atlas);
	C2D_Fini();
	C3D_Fini();
}

void begin() { C3D_FrameBegin(C3D_FRAME_SYNCDRAW); }
void end() { C3D_FrameEnd(0); }
void target(Screen s, Color clear) {
	C2D_TargetClear(targets[s], clear);
	C2D_SceneBegin(targets[s]);
	ox = oy = 0;
}
void offset(float x, float y) { ox = int(x); oy = int(y); }

// Snap to whole pixels, so edges never blur or shimmer.
static float snap(float v) { return floorf(v + 0.5f); }
void rect(float x, float y, float w, float h, Color c) {
	C2D_DrawRectSolid(snap(x + ox), snap(y + oy), 0, snap(w), snap(h), c);
}
void rectV(float x, float y, float w, float h, Color a, Color b) {
	C2D_DrawRectangle(snap(x + ox), snap(y + oy), 0, snap(w), snap(h), a, a, b, b);
}
void rectH(float x, float y, float w, float h, Color a, Color b) {
	C2D_DrawRectangle(snap(x + ox), snap(y + oy), 0, snap(w), snap(h), a, b, a, b);
}

static void draw(AtlasRect r, float x, float y, float scale, const C2D_ImageTint* tint) {
	Tex3DS_SubTexture sub = {
		r.w, r.h,
		r.x / float(ATLAS_W), 1 - r.y / float(ATLAS_H),
		(r.x + r.w) / float(ATLAS_W), 1 - (r.y + r.h) / float(ATLAS_H),
	};
	C2D_DrawImageAt({&atlas, &sub}, snap(x + ox), snap(y + oy), 0, tint, scale, scale);
}
void image(AtlasRect r, float x, float y, float scale, Color top, Color bottom) {
	C2D_ImageTint t;
	C2D_TopImageTint(&t, top, 1);
	C2D_BottomImageTint(&t, bottom, 1);
	draw(r, x, y, scale, &t);
}
void image(AtlasRect r, float x, float y, float scale) { draw(r, x, y, scale, nullptr); }
}
