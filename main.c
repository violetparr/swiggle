// Swiggle — draw on the touch screen, press play, and hear your doodle.
// Each separate line becomes its own instrument. The vibe button (the swiggle)
// changes the sound: Star, Heart, Water, Moon.
//
// Built with libctru + citro2d (devkitPro).

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- constants
#define TOP_W 400
#define BOT_W 320
#define SCR_H 240
#define TOP_OX 40.0f            // where the 320px drawing sits on the 400px top screen

#define MAX_PTS 2500
#define MAX_STROKES 96
#define STEPS 32                // musical steps across the screen (8th notes)
#define COL_W (BOT_W / STEPS)   // 10px per step

#define SAMPLE_RATE 32000
#define BUF_SAMPLES 1024
#define NUM_BUFS 4
#define MAX_VOICES 24
#define DELAY_MAX (SAMPLE_RATE / 2)
#define SINE_N 1024

#define FADE_PX 110.0f          // how far behind the bar a line takes to fade back to black
#define MAX_PARTICLES 160

#define BTN_R 11.0f
#define SWIG_X 305.0f
#define SWIG_Y 15.0f
#define PLAY_X 305.0f
#define PLAY_Y 225.0f

#define PI_F 3.14159265f

// ---------------------------------------------------------------- data types
typedef struct { s16 x, y; } Pt;
typedef struct { int start, count; } Stroke;

enum { VIBE_STAR, VIBE_HEART, VIBE_WATER, VIBE_MOON, NUM_VIBES };
enum { ROLE_LEAD, ROLE_BASS, ROLE_PLUCK, ROLE_PAD, NUM_ROLES };
enum { W_SINE, W_TRI, W_SQUARE, W_PULSE, W_SAW };

typedef struct {
	u8 wave, wave2;
	float detune, mix2;        // second oscillator
	float a, d, s, r;          // envelope (seconds / level)
	float vibDepth, vibRate;   // vibrato
	float pitchStart, pitchTime; // pitch glide into the note (ratio, seconds); 0 = none
	float fmRatio, fmIndex;    // FM bell / pluck shimmer
	float cutoff;              // one-pole low-pass (0..1, 1 = open)
	float gain;
	int octave;
} Patch;

typedef struct {
	const char* name;
	const char* desc;
	float bpm;
	int root;
	int scale[8];
	int scaleLen;
	float delayTime, feedback, wet;
	u32 palette[4];   // pastel colour per instrument (0xRRGGBB)
	u32 skyTop, skyBot;
	Patch patch[NUM_ROLES];
} Vibe;

// ---------------------------------------------------------------- the vibes
static const Vibe vibes[NUM_VIBES] = {
	{ // STAR: sparkly electronic, chiptune-y cartoon soundtrack feel
		"Starlight", "sparkly electronic synths", 128.0f, 60,
		{0, 2, 4, 7, 9}, 5, 0.1875f, 0.35f, 0.30f,
		{0xC9B6FF, 0xA8EFD0, 0xFFE9A0, 0xA9D8FF}, 0x2B1B4F, 0x6A4C93,
		{
			{.wave=W_PULSE, .wave2=W_SQUARE, .detune=1.005f, .mix2=0.4f, .a=0.005f, .d=0.25f, .s=0.5f, .r=0.15f,
			 .vibDepth=0.006f, .vibRate=5.5f, .cutoff=0.5f, .gain=0.30f, .octave=0},
			{.wave=W_TRI, .a=0.005f, .d=0.3f, .s=0.6f, .r=0.1f, .cutoff=1.0f, .gain=0.60f, .octave=-1},
			{.wave=W_SQUARE, .a=0.001f, .d=0.12f, .s=0.0f, .r=0.08f, .cutoff=0.35f, .gain=0.30f, .octave=1},
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.008f, .mix2=0.5f, .a=0.08f, .d=0.6f, .s=0.5f, .r=0.4f,
			 .vibDepth=0.003f, .vibRate=4.0f, .cutoff=0.08f, .gain=0.35f, .octave=0},
		}
	},
	{ // HEART: soft orchestra (strings, cello, harp, flute)
		"Heartstrings", "a soft dreamy orchestra", 84.0f, 55,
		{0, 2, 4, 5, 7, 9, 11}, 7, 0.35f, 0.30f, 0.35f,
		{0xFFB7CE, 0xFFD3B0, 0xF7A1B5, 0xD9C2FF}, 0x4A1F3D, 0xB0577A,
		{
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.004f, .mix2=0.5f, .a=0.12f, .d=0.5f, .s=0.8f, .r=0.5f,
			 .vibDepth=0.004f, .vibRate=5.0f, .cutoff=0.06f, .gain=0.50f, .octave=0},
			{.wave=W_SAW, .a=0.06f, .d=0.4f, .s=0.8f, .r=0.4f, .cutoff=0.04f, .gain=0.70f, .octave=-1},
			{.wave=W_SINE, .a=0.002f, .d=0.9f, .s=0.0f, .r=0.6f, .fmRatio=2.0f, .fmIndex=0.25f,
			 .cutoff=1.0f, .gain=0.45f, .octave=1},
			{.wave=W_SINE, .wave2=W_TRI, .detune=1.0f, .mix2=0.3f, .a=0.10f, .d=0.5f, .s=0.7f, .r=0.3f,
			 .vibDepth=0.006f, .vibRate=5.0f, .cutoff=0.3f, .gain=0.35f, .octave=0},
		}
	},
	{ // WATER: plinky plunky droplets, bubbles and marimba
		"Raindrop", "plinky plunky water", 110.0f, 67,
		{0, 2, 4, 7, 9}, 5, 0.22f, 0.45f, 0.35f,
		{0x9FE6F0, 0xB5F2DC, 0xB8C4FF, 0xDDF3FF}, 0x0E2F44, 0x2E7C8F,
		{
			{.wave=W_SINE, .a=0.001f, .d=0.18f, .s=0.0f, .r=0.1f, .pitchStart=0.6f, .pitchTime=0.04f,
			 .cutoff=1.0f, .gain=0.55f, .octave=0},
			{.wave=W_SINE, .a=0.002f, .d=0.35f, .s=0.0f, .r=0.2f, .pitchStart=1.5f, .pitchTime=0.05f,
			 .cutoff=1.0f, .gain=0.75f, .octave=-2},
			{.wave=W_SINE, .a=0.001f, .d=0.4f, .s=0.0f, .r=0.3f, .fmRatio=3.5f, .fmIndex=0.35f,
			 .cutoff=1.0f, .gain=0.40f, .octave=0},
			{.wave=W_TRI, .a=0.01f, .d=0.3f, .s=0.2f, .r=0.3f, .pitchStart=0.7f, .pitchTime=0.1f,
			 .vibDepth=0.02f, .vibRate=9.0f, .cutoff=0.6f, .gain=0.30f, .octave=0},
		}
	},
	{ // MOON: sleepy lo-fi glow with long echoes
		"Moonbeam", "sleepy lo-fi glow", 76.0f, 57,
		{0, 3, 5, 7, 10}, 5, 0.42f, 0.50f, 0.40f,
		{0xD6C8FF, 0xA7B8E8, 0xFFE7B3, 0xE6B8D8}, 0x141B33, 0x3B3F6B,
		{
			{.wave=W_TRI, .wave2=W_SINE, .detune=2.0f, .mix2=0.25f, .a=0.02f, .d=0.8f, .s=0.3f, .r=0.8f,
			 .vibDepth=0.005f, .vibRate=3.0f, .cutoff=0.7f, .gain=0.45f, .octave=0},
			{.wave=W_SINE, .a=0.01f, .d=0.6f, .s=0.5f, .r=0.5f, .cutoff=1.0f, .gain=0.70f, .octave=-1},
			{.wave=W_SINE, .a=0.002f, .d=1.2f, .s=0.0f, .r=1.0f, .fmRatio=1.0f, .fmIndex=0.15f,
			 .cutoff=1.0f, .gain=0.35f, .octave=1},
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.01f, .mix2=0.5f, .a=0.4f, .d=1.0f, .s=0.7f, .r=1.2f,
			 .cutoff=0.03f, .gain=0.40f, .octave=0},
		}
	},
};

// ---------------------------------------------------------------- state
static Pt pts[MAX_PTS];
static int npts;
static Stroke strokes[MAX_STROKES];
static int nstrokes;

static int vibe = VIBE_STAR;
static bool menuOpen;
static bool ghostMode;           // X: hide the line art, only the glow shows

static bool playing;
static double stepPos;           // position in steps, driven by the audio clock
static int lastStep = -1;
static float glowMaster;
static float playX;
static bool wrapped;

typedef struct {
	bool on;
	const Patch* p;
	float ph1, ph2, phm, inc, vibPh;
	float env, aInc, dK, rK;
	int stage, gate;
	float pitchMul, pitchK;
	float lp;
} Voice;
static Voice voices[MAX_VOICES];

static float sineTab[SINE_N];
static float delayBuf[DELAY_MAX];
static int dIdx;
static float fbLp;

static ndspWaveBuf waveBuf[NUM_BUFS];
static s16* audioMem;

typedef struct {
	bool on;
	float x, y, vx, vy, life, size, spin;
	u32 rgb;
	int shape;
} Particle;
static Particle parts[MAX_PARTICLES];

// ---------------------------------------------------------------- colour helpers
static inline u32 rgba(u32 rgb, u8 a) {
	return C2D_Color32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, a);
}

static inline u32 lerpCol(u32 rgbA, u8 aA, u32 rgbB, u8 aB, float t) {
	if (t < 0) t = 0;
	if (t > 1) t = 1;
	float u = 1.0f - t;
	u8 r = (u8)(((rgbA >> 16) & 0xFF) * u + ((rgbB >> 16) & 0xFF) * t);
	u8 g = (u8)(((rgbA >> 8) & 0xFF) * u + ((rgbB >> 8) & 0xFF) * t);
	u8 b = (u8)((rgbA & 0xFF) * u + (rgbB & 0xFF) * t);
	u8 a = (u8)(aA * u + aB * t);
	return C2D_Color32(r, g, b, a);
}

// ---------------------------------------------------------------- synth
static inline float sinLook(float ph) {
	ph -= floorf(ph);
	return sineTab[(int)(ph * SINE_N) & (SINE_N - 1)];
}

static inline float osc(int w, float ph) {
	ph -= floorf(ph);
	switch (w) {
		case W_SINE:   return sineTab[(int)(ph * SINE_N) & (SINE_N - 1)];
		case W_TRI:    return 4.0f * fabsf(ph - 0.5f) - 1.0f;
		case W_SQUARE: return ph < 0.5f ? 0.8f : -0.8f;
		case W_PULSE:  return ph < 0.25f ? 0.8f : -0.8f;
		case W_SAW:
		default:       return 2.0f * ph - 1.0f;
	}
}

static void noteOn(const Patch* p, int midi, int gateSamples) {
	Voice* v = NULL;
	for (int i = 0; i < MAX_VOICES; i++)
		if (!voices[i].on) { v = &voices[i]; break; }
	if (!v) { // steal the quietest voice
		v = &voices[0];
		for (int i = 1; i < MAX_VOICES; i++)
			if (voices[i].env < v->env) v = &voices[i];
	}
	float freq = 440.0f * powf(2.0f, (midi - 69) / 12.0f);
	memset(v, 0, sizeof(*v));
	v->on = true;
	v->p = p;
	v->inc = freq / SAMPLE_RATE;
	v->vibPh = (rand() & 255) / 256.0f;
	v->aInc = 1.0f / (fmaxf(p->a, 0.001f) * SAMPLE_RATE);
	v->dK = expf(-4.0f / (fmaxf(p->d, 0.01f) * SAMPLE_RATE));
	v->rK = expf(-5.0f / (fmaxf(p->r, 0.01f) * SAMPLE_RATE));
	v->gate = gateSamples;
	v->pitchMul = p->pitchStart > 0 ? p->pitchStart : 1.0f;
	v->pitchK = p->pitchTime > 0 ? expf(-4.0f / (p->pitchTime * SAMPLE_RATE)) : 0.0f;
}

static inline float renderVoice(Voice* v) {
	const Patch* p = v->p;
	float vib = 1.0f;
	if (p->vibDepth > 0) {
		vib += p->vibDepth * sinLook(v->vibPh);
		v->vibPh += p->vibRate / SAMPLE_RATE;
		if (v->vibPh >= 1) v->vibPh -= 1;
	}
	v->pitchMul = 1.0f + (v->pitchMul - 1.0f) * v->pitchK;
	float inc = v->inc * vib * v->pitchMul;

	float mod = 0;
	if (p->fmIndex > 0) {
		mod = p->fmIndex * v->env * sinLook(v->phm);
		v->phm += inc * p->fmRatio;
		v->phm -= floorf(v->phm);
	}
	float x = osc(p->wave, v->ph1 + mod);
	if (p->mix2 > 0) {
		x = x * (1.0f - p->mix2) + p->mix2 * osc(p->wave2, v->ph2 + mod);
		v->ph2 += inc * p->detune;
		v->ph2 -= floorf(v->ph2);
	}
	v->ph1 += inc;
	v->ph1 -= floorf(v->ph1);
	v->lp += p->cutoff * (x - v->lp);

	switch (v->stage) {
		case 0:
			v->env += v->aInc;
			if (v->env >= 1.0f) { v->env = 1.0f; v->stage = 1; }
			break;
		case 1:
			v->env = p->s + (v->env - p->s) * v->dK;
			break;
		default:
			v->env *= v->rK;
			if (v->env < 0.0005f) v->on = false;
			break;
	}
	if (v->stage < 2 && --v->gate <= 0) v->stage = 2;
	return v->lp * v->env * p->gain;
}

// ---------------------------------------------------------------- particles
static void spawnParticle(float x, float y, u32 rgb) {
	for (int i = 0; i < MAX_PARTICLES; i++) {
		Particle* q = &parts[i];
		if (q->on) continue;
		q->on = true;
		q->x = x + TOP_OX;
		q->y = y;
		q->vx = ((rand() % 100) - 50) / 120.0f;
		q->vy = -0.4f - (rand() % 100) / 120.0f;
		q->life = 1.0f;
		q->size = 3.0f + (rand() % 100) / 30.0f;
		q->spin = ((rand() % 100) - 50) / 800.0f;
		q->rgb = rgb;
		q->shape = vibe;
		return;
	}
}

// ---------------------------------------------------------------- sequencer
static float stepSamples(void) {
	return SAMPLE_RATE * 60.0f / vibes[vibe].bpm / 2.0f;
}

// Is stroke `si` in column `col`? If so give its average height and the note.
static bool strokeInCol(int si, int col, int role, int* midiOut, float* yOut) {
	const Vibe* V = &vibes[vibe];
	int x0 = col * COL_W, x1 = x0 + COL_W;
	int sum = 0, cnt = 0;
	const Stroke* s = &strokes[si];
	for (int i = s->start; i < s->start + s->count; i++)
		if (pts[i].x >= x0 && pts[i].x < x1) { sum += pts[i].y; cnt++; }
	if (!cnt) return false;
	float y = (float)sum / cnt;
	int range = V->scaleLen * 2 + 1;   // a bit over two octaves, top of screen = high
	int deg = (int)((1.0f - y / SCR_H) * range);
	if (deg < 0) deg = 0;
	if (deg >= range) deg = range - 1;
	int midi = V->root + V->scale[deg % V->scaleLen] + 12 * (deg / V->scaleLen)
	         + 12 * V->patch[role].octave;
	if (midiOut) *midiOut = midi;
	if (yOut) *yOut = y;
	return true;
}

static void triggerStep(int col) {
	const Vibe* V = &vibes[vibe];
	int ss = (int)stepSamples();
	for (int si = 0; si < nstrokes; si++) {
		int role = si % NUM_ROLES;
		int midi;
		float y;
		if (!strokeInCol(si, col, role, &midi, &y)) continue;

		// Leads tie notes of the same pitch, pads hold for as long as the line runs.
		bool tie = (role == ROLE_LEAD || role == ROLE_PAD);
		int len = 1;
		if (tie) {
			int pm;
			if (col > 0 && strokeInCol(si, col - 1, role, &pm, NULL) && (role == ROLE_PAD || pm == midi))
				continue;
			while (col + len < STEPS && strokeInCol(si, col + len, role, &pm, NULL)
			       && (role == ROLE_PAD || pm == midi))
				len++;
		}
		noteOn(&V->patch[role], midi, (int)(len * ss * 0.9f));
		spawnParticle(col * COL_W + COL_W / 2, y, V->palette[role]);
	}
}

static void fillAudio(s16* out, int n) {
	const Vibe* V = &vibes[vibe];
	int dlen = (int)(V->delayTime * SAMPLE_RATE);
	if (dlen > DELAY_MAX) dlen = DELAY_MAX;
	if (dlen < 1) dlen = 1;
	if (dIdx >= dlen) dIdx = 0;
	double stepInc = 1.0 / stepSamples();

	for (int i = 0; i < n; i++) {
		if (playing) {
			int s = (int)stepPos;
			if (s != lastStep) { lastStep = s; triggerStep(s % STEPS); }
			stepPos += stepInc;
		}
		float dry = 0;
		for (int k = 0; k < MAX_VOICES; k++)
			if (voices[k].on) dry += renderVoice(&voices[k]);

		float y = delayBuf[dIdx];
		fbLp += 0.35f * (y - fbLp);              // darker, warmer echoes
		delayBuf[dIdx] = dry + fbLp * V->feedback;
		if (++dIdx >= dlen) dIdx = 0;

		float m = (dry + y * V->wet) * 0.5f;
		if (m > 1.0f) m = 1.0f;
		else if (m < -1.0f) m = -1.0f;
		else m = m * (1.5f - 0.5f * m * m);      // gentle soft clip
		out[i] = (s16)(m * 30000.0f);
	}
}

static bool audioInit(void) {
	if (R_FAILED(ndspInit())) return false;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspChnReset(0);
	ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
	ndspChnSetRate(0, SAMPLE_RATE);
	ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
	float mix[12] = {0};
	mix[0] = mix[1] = 1.0f;
	ndspChnSetMix(0, mix);

	audioMem = (s16*)linearAlloc(BUF_SAMPLES * NUM_BUFS * sizeof(s16));
	if (!audioMem) { ndspExit(); return false; }
	memset(waveBuf, 0, sizeof(waveBuf));
	for (int i = 0; i < NUM_BUFS; i++) {
		waveBuf[i].data_vaddr = &audioMem[i * BUF_SAMPLES];
		waveBuf[i].nsamples = BUF_SAMPLES;
		fillAudio(waveBuf[i].data_pcm16, BUF_SAMPLES);
		DSP_FlushDataCache(waveBuf[i].data_pcm16, BUF_SAMPLES * sizeof(s16));
		ndspChnWaveBufAdd(0, &waveBuf[i]);
	}
	return true;
}

static void audioPump(void) {
	for (int i = 0; i < NUM_BUFS; i++) {
		if (waveBuf[i].status != NDSP_WBUF_DONE) continue;
		fillAudio(waveBuf[i].data_pcm16, BUF_SAMPLES);
		DSP_FlushDataCache(waveBuf[i].data_pcm16, BUF_SAMPLES * sizeof(s16));
		ndspChnWaveBufAdd(0, &waveBuf[i]);
	}
}

// ---------------------------------------------------------------- drawing input
static void addPoint(int x, int y) {
	if (nstrokes == 0 || npts >= MAX_PTS) return;
	Stroke* s = &strokes[nstrokes - 1];
	if (s->count > 0) {
		Pt last = pts[npts - 1];
		float dx = x - last.x, dy = y - last.y;
		float d = sqrtf(dx * dx + dy * dy);
		if (d < 3.0f) return;
		// fill gaps from fast strokes so every column the line crosses plays
		int steps = (int)(d / 5.0f);
		for (int k = 1; k < steps && npts < MAX_PTS; k++) {
			float t = (float)k / steps;
			pts[npts++] = (Pt){ (s16)(last.x + dx * t), (s16)(last.y + dy * t) };
			s->count++;
		}
		if (npts >= MAX_PTS) return;
	}
	pts[npts++] = (Pt){ (s16)x, (s16)y };
	s->count++;
}

static bool beginStroke(int x, int y) {
	if (nstrokes >= MAX_STROKES || npts >= MAX_PTS - 2) return false;
	strokes[nstrokes].start = npts;
	strokes[nstrokes].count = 0;
	nstrokes++;
	addPoint(x, y);
	return true;
}

static void undoStroke(void) {
	if (nstrokes == 0) return;
	npts = strokes[nstrokes - 1].start;
	nstrokes--;
}

// ---------------------------------------------------------------- shapes
static void drawStar(float cx, float cy, float r, float rot, u32 c) {
	for (int k = 0; k < 10; k++) {
		float a0 = -PI_F / 2 + rot + k * PI_F / 5, a1 = a0 + PI_F / 5;
		float r0 = (k & 1) ? r * 0.45f : r, r1 = (k & 1) ? r : r * 0.45f;
		C2D_DrawTriangle(cx, cy, c, cx + cosf(a0) * r0, cy + sinf(a0) * r0, c,
		                 cx + cosf(a1) * r1, cy + sinf(a1) * r1, c, 0);
	}
}

static void drawHeart(float cx, float cy, float s, u32 c) {
	C2D_DrawCircleSolid(cx - s * 0.48f, cy - s * 0.25f, 0, s * 0.52f, c);
	C2D_DrawCircleSolid(cx + s * 0.48f, cy - s * 0.25f, 0, s * 0.52f, c);
	C2D_DrawTriangle(cx - s * 0.98f, cy - s * 0.10f, c, cx + s * 0.98f, cy - s * 0.10f, c,
	                 cx, cy + s * 0.95f, c, 0);
}

static void drawDrop(float cx, float cy, float s, u32 c) {
	C2D_DrawCircleSolid(cx, cy + s * 0.3f, 0, s * 0.62f, c);
	C2D_DrawTriangle(cx, cy - s * 0.95f, c, cx - s * 0.58f, cy + s * 0.12f, c,
	                 cx + s * 0.58f, cy + s * 0.12f, c, 0);
}

static void drawMoon(float cx, float cy, float s, u32 c, u32 bg) {
	C2D_DrawCircleSolid(cx, cy, 0, s * 0.8f, c);
	C2D_DrawCircleSolid(cx + s * 0.38f, cy - s * 0.25f, 0, s * 0.66f, bg);
}

static void drawSparkle(float cx, float cy, float s, u32 c) {
	float w = s * 0.22f;
	C2D_DrawTriangle(cx, cy - s, c, cx - w, cy, c, cx + w, cy, c, 0);
	C2D_DrawTriangle(cx, cy + s, c, cx - w, cy, c, cx + w, cy, c, 0);
	C2D_DrawTriangle(cx - s, cy, c, cx, cy - w, c, cx, cy + w, c, 0);
	C2D_DrawTriangle(cx + s, cy, c, cx, cy - w, c, cx, cy + w, c, 0);
}

static void drawVibeIcon(int v, float cx, float cy, float s, u32 c, u32 bg) {
	switch (v) {
		case VIBE_STAR:  drawStar(cx, cy, s, 0, c); break;
		case VIBE_HEART: drawHeart(cx, cy, s * 0.9f, c); break;
		case VIBE_WATER: drawDrop(cx, cy, s, c); break;
		default:         drawMoon(cx, cy, s, c, bg); break;
	}
}

static void drawSwiggle(float cx, float cy, u32 c) {
	float px = cx - 7, py = cy;
	for (int i = 1; i <= 10; i++) {
		float x = cx - 7 + i * 1.4f;
		float y = cy + sinf(i / 10.0f * 2 * PI_F) * 3.5f;
		C2D_DrawLine(px, py, c, x, y, c, 2.0f, 0);
		px = x; py = y;
	}
}

// ---------------------------------------------------------------- rendering
static float glowFor(float x) {
	if (glowMaster <= 0) return 0;
	float d = playX - x;
	if (d < 0) {
		if (!wrapped) return 0;
		d += BOT_W;                      // the tail of the last loop keeps fading
	}
	if (d > FADE_PX) return 0;
	float t = 1.0f - d / FADE_PX;
	return t * t * glowMaster;
}

static void drawStrokes(float ox, u32 ink, u8 inkA, float thick) {
	const Vibe* V = &vibes[vibe];
	for (int si = 0; si < nstrokes; si++) {
		const Stroke* s = &strokes[si];
		u32 col = V->palette[si % NUM_ROLES];
		// soft halo where the music has just touched the line
		for (int i = s->start; i < s->start + s->count; i += 2) {
			float g = glowFor(pts[i].x);
			if (g > 0.03f)
				C2D_DrawCircleSolid(ox + pts[i].x, pts[i].y, 0, 2.0f + 7.0f * g, rgba(col, (u8)(110 * g)));
		}
		u32 prevC = 0;
		for (int i = s->start; i < s->start + s->count; i++) {
			float g = glowFor(pts[i].x);
			u32 c = lerpCol(ink, inkA, col, 255, g * 1.4f);
			if (i > s->start)
				C2D_DrawLine(ox + pts[i - 1].x, pts[i - 1].y, prevC, ox + pts[i].x, pts[i].y, c, thick, 0);
			C2D_DrawCircleSolid(ox + pts[i].x, pts[i].y, 0, thick * 0.5f, c);
			prevC = c;
		}
	}
}

static void drawPlayhead(float ox, u32 tint, float alpha) {
	if (glowMaster <= 0.01f) return;
	u8 a = (u8)(alpha * glowMaster);
	u32 clear = rgba(tint, 0), soft = rgba(tint, (u8)(a * 0.35f));
	C2D_DrawRectangle(ox + playX - 10, 0, 0, 10, SCR_H, clear, soft, clear, soft);
	C2D_DrawRectangle(ox + playX + 2, 0, 0, 8, SCR_H, soft, clear, soft, clear);
	C2D_DrawRectSolid(ox + playX, 0, 0, 2, SCR_H, rgba(tint, a));
}

static void drawText(C2D_TextBuf buf, const char* str, float x, float y, float sc, u32 c) {
	C2D_Text t;
	C2D_TextParse(&t, buf, str);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor, x, y, 0, sc, sc, c);
}

static void drawTop(C2D_TextBuf tbuf, bool audioOk) {
	const Vibe* V = &vibes[vibe];
	u32 a = rgba(V->skyTop, 255), b = rgba(V->skyBot, 255);
	C2D_DrawRectangle(0, 0, 0, TOP_W, SCR_H, a, a, b, b);

	// faint frame for the mirrored canvas
	C2D_DrawRectSolid(TOP_OX, 0, 0, BOT_W, SCR_H, C2D_Color32(255, 255, 255, 12));

	drawPlayhead(TOP_OX, 0xFFFFFF, 90);
	drawStrokes(TOP_OX, 0xFFFFFF, ghostMode ? 0 : 45, 3.0f);

	for (int i = 0; i < MAX_PARTICLES; i++) {
		Particle* q = &parts[i];
		if (!q->on) continue;
		u32 c = rgba(q->rgb, (u8)(230 * q->life));
		switch (q->shape) {
			case VIBE_STAR:  drawStar(q->x, q->y, q->size, q->spin * 60 * (1 - q->life), c); break;
			case VIBE_HEART: drawHeart(q->x, q->y, q->size * 0.8f, c); break;
			case VIBE_WATER: drawDrop(q->x, q->y, q->size * 0.8f, c); break;
			default:         drawSparkle(q->x, q->y, q->size, c); break;
		}
	}

	if (!tbuf) return;   // system font unavailable: skip text rather than crash
	C2D_TextBufClear(tbuf);
	drawText(tbuf, V->name, 10, 6, 0.75f, C2D_Color32(255, 255, 255, 240));
	drawText(tbuf, V->desc, 12, 30, 0.45f, C2D_Color32(255, 255, 255, 170));
	if (!audioOk)
		drawText(tbuf, "No sound: dump DSP firmware with DSP1 first", 10, 200, 0.42f,
		         C2D_Color32(255, 210, 210, 255));
	drawText(tbuf, "L/R vibe  X hide lines  B undo  Y clear  START quit",
	         10, 222, 0.4f, C2D_Color32(255, 255, 255, 140));
}

static void drawBottom(void) {
	const Vibe* V = &vibes[vibe];
	const u32 paper = 0xFBF7F0;

	drawPlayhead(0, V->palette[0], 150);
	drawStrokes(0, 0x2A2A2A, ghostMode ? 0 : 255, 3.0f);

	// --- swiggle (vibe) button, top-right
	u32 btnBg = C2D_Color32(255, 255, 255, 235);
	u32 btnRing = rgba(V->palette[0], 255);
	C2D_DrawCircleSolid(SWIG_X, SWIG_Y, 0, BTN_R + 1.5f, btnRing);
	C2D_DrawCircleSolid(SWIG_X, SWIG_Y, 0, BTN_R, btnBg);
	drawSwiggle(SWIG_X, SWIG_Y, C2D_Color32(60, 60, 70, 255));

	// --- vibe menu pops out to the left of the swiggle
	if (menuOpen) {
		float left = SWIG_X - 28 * NUM_VIBES - 12;
		C2D_DrawRectSolid(left, SWIG_Y - 13, 0, SWIG_X - 14 - left, 26, btnBg);
		C2D_DrawCircleSolid(left, SWIG_Y, 0, 13, btnBg);
		for (int i = 0; i < NUM_VIBES; i++) {
			float cx = SWIG_X - 28 * (i + 1), cy = SWIG_Y;
			if (i == vibe) C2D_DrawCircleSolid(cx, cy, 0, 12, rgba(vibes[i].palette[0], 140));
			u32 ic = rgba(vibes[i].palette[i == VIBE_HEART ? 2 : 0], 255);
			if (i == VIBE_STAR) ic = rgba(0xF5C542, 255);
			if (i == VIBE_WATER) ic = rgba(0x5BC8E0, 255);
			if (i == VIBE_MOON) ic = rgba(0x9C8CE0, 255);
			drawVibeIcon(i, cx, cy, 8.0f, ic, i == vibe ? rgba(vibes[i].palette[0], 255) : btnBg);
		}
	}

	// --- play / stop button, bottom-right
	C2D_DrawCircleSolid(PLAY_X, PLAY_Y, 0, BTN_R + 1.5f, btnRing);
	C2D_DrawCircleSolid(PLAY_X, PLAY_Y, 0, BTN_R, btnBg);
	u32 ic = C2D_Color32(60, 60, 70, 255);
	if (playing)
		C2D_DrawRectSolid(PLAY_X - 4, PLAY_Y - 4, 0, 8, 8, ic);
	else
		C2D_DrawTriangle(PLAY_X - 3, PLAY_Y - 5.5f, ic, PLAY_X - 3, PLAY_Y + 5.5f, ic,
		                 PLAY_X + 5.5f, PLAY_Y, ic, 0);
	(void)paper;
}

// ---------------------------------------------------------------- input
static bool near(float x, float y, float cx, float cy, float r) {
	float dx = x - cx, dy = y - cy;
	return dx * dx + dy * dy <= r * r;
}

static void togglePlay(void) {
	playing = !playing;
	if (playing) {
		stepPos = 0;
		lastStep = -1;
		glowMaster = 1.0f;
	}
}

static void setVibe(int v) {
	vibe = (v + NUM_VIBES) % NUM_VIBES;
	for (int i = 0; i < MAX_VOICES; i++)   // let old notes ring out gently
		if (voices[i].on) voices[i].stage = 2;
}

// returns true if the tap hit a UI element
static bool handleTap(int x, int y) {
	if (near(x, y, SWIG_X, SWIG_Y, BTN_R + 5)) { menuOpen = !menuOpen; return true; }
	if (near(x, y, PLAY_X, PLAY_Y, BTN_R + 5)) { togglePlay(); return true; }
	if (menuOpen) {
		for (int i = 0; i < NUM_VIBES; i++)
			if (near(x, y, SWIG_X - 28 * (i + 1), SWIG_Y, 13)) { setVibe(i); menuOpen = false; return true; }
		menuOpen = false;               // tapping elsewhere closes the menu
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv) {
	(void)argc; (void)argv;
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(20000);
	C2D_Prepare();
	C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget* bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	// citro2d halts the app (svcBreak) if the shared system font can't be mapped,
	// which can happen when running as an installed CIA. Check first.
	C2D_TextBuf tbuf = R_SUCCEEDED(fontEnsureMapped()) ? C2D_TextBufNew(1024) : NULL;

	for (int i = 0; i < SINE_N; i++) sineTab[i] = sinf(2 * PI_F * i / SINE_N);
	srand((unsigned)osGetTime());
	bool audioOk = audioInit();

	enum { T_NONE, T_DRAW, T_UI } touchMode = T_NONE;

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown(), held = hidKeysHeld(), up = hidKeysUp();
		if (down & KEY_START) break;

		touchPosition tp;
		hidTouchRead(&tp);
		if (down & KEY_TOUCH) {
			if (handleTap(tp.px, tp.py)) touchMode = T_UI;
			else touchMode = beginStroke(tp.px, tp.py) ? T_DRAW : T_NONE;
		} else if ((held & KEY_TOUCH) && touchMode == T_DRAW) {
			addPoint(tp.px, tp.py);
		}
		if (up & KEY_TOUCH) touchMode = T_NONE;

		if (down & KEY_A) togglePlay();
		if (down & KEY_X) ghostMode = !ghostMode;
		if (down & KEY_B) undoStroke();
		if (down & KEY_Y) { nstrokes = 0; npts = 0; }
		if (down & KEY_R) setVibe(vibe + 1);
		if (down & KEY_L) setVibe(vibe - 1);

		if (audioOk) audioPump();
		else if (playing) stepPos += 1.0 / 60.0 * vibes[vibe].bpm / 30.0; // silent fallback

		// visual playhead follows what you're actually hearing (minus buffer latency)
		double vis = stepPos - (double)(BUF_SAMPLES * 2) / stepSamples();
		if (vis < 0) vis = 0;
		if (playing) {
			wrapped = vis >= STEPS;
			playX = (float)fmod(vis, STEPS) * COL_W;
			glowMaster = 1.0f;
		} else if (glowMaster > 0) {
			glowMaster -= 1.0f / 40.0f;
		}

		for (int i = 0; i < MAX_PARTICLES; i++) {
			Particle* q = &parts[i];
			if (!q->on) continue;
			q->x += q->vx;
			q->y += q->vy;
			q->vy -= 0.01f;
			q->life -= 1.0f / 75.0f;
			if (q->life <= 0) q->on = false;
		}

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
		C2D_SceneBegin(top);
		drawTop(tbuf, audioOk);

		C2D_TargetClear(bot, C2D_Color32(0xFB, 0xF7, 0xF0, 255));
		C2D_SceneBegin(bot);
		drawBottom();
		C3D_FrameEnd(0);
	}

	if (audioOk) {
		ndspChnWaveBufClear(0);
		ndspExit();
		linearFree(audioMem);
	}
	if (tbuf) C2D_TextBufDelete(tbuf);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
