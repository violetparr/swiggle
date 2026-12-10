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
#define MAX_VOICES 40
#define MAX_PENDING 96
#define DELAY_MAX (SAMPLE_RATE * 7 / 10)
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
enum { W_SINE, W_TRI, W_SQUARE, W_PULSE, W_SAW, W_NOISE };
enum { AMB_PAD, AMB_MALLET, AMB_AIR, NUM_AMB };

typedef struct {
	u8 wave, wave2;
	float detune, mix2;            // second oscillator (detune is a pitch ratio)
	float a, d, s, r;              // envelope (seconds / sustain level)
	float vibDepth, vibRate, vibDelay; // vibrato that fades in after vibDelay seconds
	float pitchStart, pitchTime;   // pitch glide into the note (ratio, seconds); 0 = none
	float fmRatio, fmIndex;        // FM shimmer for bells, harps, marimbas
	float cutoff, fenv, q;         // resonant low-pass in Hz (0 = off), envelope sweep in Hz, damping
	float lfoRate, lfoDepth;       // slow filter wobble (Hz, Hz of cutoff)
	float gain;
	int octave;
} Patch;

typedef struct {
	const char* name;
	const char* desc;
	float bpm;
	int tonic;                     // MIDI note at the bottom of the screen
	const int* mode;               // 7-note scale
	int prog[4];                   // chord (scale degree) for each quarter of the screen
	bool sevenths;
	float delayTime, delayFb, delayWet;
	float revSize, revWet;
	u32 palette[4];                // pastel colour per instrument (0xRRGGBB)
	u32 skyTop, skyBot;
	Patch patch[NUM_ROLES];
	Patch amb[NUM_AMB];            // the generative soundscape under the drawing
} Vibe;

static const int MODE_MAJOR[7]  = {0, 2, 4, 5, 7, 9, 11};
static const int MODE_LYDIAN[7] = {0, 2, 4, 6, 7, 9, 11};
static const int MODE_DORIAN[7] = {0, 2, 3, 5, 7, 9, 10};

// ---------------------------------------------------------------- the vibes
static const Vibe vibes[NUM_VIBES] = {
	{ // STAR: bright electronic cartoon-soundtrack synths. I - V - vi - IV
		.name = "Starlight", .desc = "sparkly electronic synths", .bpm = 124, .tonic = 60,
		.mode = MODE_MAJOR, .prog = {0, 4, 5, 3}, .sevenths = false,
		.delayTime = 0.363f, .delayFb = 0.35f, .delayWet = 0.28f, .revSize = 0.82f, .revWet = 0.25f,
		.palette = {0xC9B6FF, 0xA8EFD0, 0xFFE9A0, 0xA9D8FF}, .skyTop = 0x2B1B4F, .skyBot = 0x6A4C93,
		.patch = {
			{.wave=W_PULSE, .wave2=W_SAW, .detune=1.006f, .mix2=0.35f, .a=0.01f, .d=0.4f, .s=0.55f, .r=0.35f,
			 .vibDepth=0.007f, .vibRate=5.5f, .vibDelay=0.25f, .cutoff=1800, .fenv=2600, .q=0.55f, .gain=0.30f},
			{.wave=W_TRI, .wave2=W_SQUARE, .detune=1.0f, .mix2=0.25f, .a=0.005f, .d=0.25f, .s=0.5f, .r=0.15f,
			 .cutoff=900, .fenv=600, .q=0.8f, .gain=0.55f, .octave=-2},
			{.wave=W_SINE, .a=0.001f, .d=0.35f, .s=0.0f, .r=0.4f, .fmRatio=4.0f, .fmIndex=0.45f,
			 .gain=0.32f, .octave=1},
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.0075f, .mix2=0.5f, .a=0.35f, .d=1.5f, .s=0.6f, .r=1.4f,
			 .vibDepth=0.003f, .vibRate=4.0f, .cutoff=700, .fenv=700, .q=0.9f, .gain=0.22f},
		},
		.amb = {
			{.wave=W_PULSE, .wave2=W_SAW, .detune=1.012f, .mix2=0.5f, .a=1.8f, .d=3.0f, .s=0.8f, .r=3.0f,
			 .vibDepth=0.004f, .vibRate=0.3f, .cutoff=650, .fenv=400, .q=0.6f, .lfoRate=0.13f, .lfoDepth=450, .gain=0.11f},
			{.wave=W_SINE, .a=0.001f, .d=0.9f, .s=0.0f, .r=0.9f, .fmRatio=3.5f, .fmIndex=0.6f, .gain=0.20f, .octave=1},
			{.wave=W_NOISE, .a=2.5f, .d=3.0f, .s=0.8f, .r=3.0f, .cutoff=2600, .q=0.25f, .lfoRate=0.09f, .lfoDepth=1400, .gain=0.05f},
		}
	},
	{ // HEART: soft orchestra - strings, cello, harp, flute/choir. I - vi - IV - V
		.name = "Heartstrings", .desc = "a soft dreamy orchestra", .bpm = 84, .tonic = 55,
		.mode = MODE_MAJOR, .prog = {0, 5, 3, 4}, .sevenths = false,
		.delayTime = 0.357f, .delayFb = 0.2f, .delayWet = 0.15f, .revSize = 0.88f, .revWet = 0.45f,
		.palette = {0xFFB7CE, 0xFFD3B0, 0xF7A1B5, 0xD9C2FF}, .skyTop = 0x4A1F3D, .skyBot = 0xB0577A,
		.patch = {
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.005f, .mix2=0.5f, .a=0.22f, .d=0.8f, .s=0.8f, .r=1.0f,
			 .vibDepth=0.006f, .vibRate=5.5f, .vibDelay=0.3f, .cutoff=1500, .fenv=1200, .q=1.0f, .gain=0.35f},
			{.wave=W_SAW, .a=0.08f, .d=0.5f, .s=0.8f, .r=0.7f, .cutoff=600, .fenv=400, .q=1.0f,
			 .gain=0.50f, .octave=-1},
			{.wave=W_SINE, .wave2=W_TRI, .detune=2.0f, .mix2=0.15f, .a=0.002f, .d=1.6f, .s=0.0f, .r=1.4f,
			 .fmRatio=2.0f, .fmIndex=0.3f, .gain=0.35f},
			{.wave=W_TRI, .wave2=W_SINE, .detune=2.0f, .mix2=0.3f, .a=0.45f, .d=1.0f, .s=0.75f, .r=1.6f,
			 .vibDepth=0.005f, .vibRate=5.0f, .vibDelay=0.4f, .cutoff=1400, .fenv=300, .q=1.1f, .gain=0.22f},
		},
		.amb = {
			{.wave=W_TRI, .wave2=W_SINE, .detune=2.003f, .mix2=0.35f, .a=2.2f, .d=3.0f, .s=0.85f, .r=3.5f,
			 .vibDepth=0.004f, .vibRate=4.5f, .vibDelay=1.0f, .cutoff=1200, .fenv=300, .q=1.0f, .lfoRate=0.07f, .lfoDepth=300, .gain=0.13f},
			{.wave=W_SINE, .a=0.001f, .d=1.4f, .s=0.0f, .r=1.4f, .fmRatio=4.0f, .fmIndex=0.3f, .gain=0.18f, .octave=1},
			{.wave=W_NOISE, .a=3.0f, .d=3.0f, .s=0.8f, .r=3.5f, .cutoff=900, .q=0.6f, .lfoRate=0.05f, .lfoDepth=400, .gain=0.05f},
		}
	},
	{ // WATER: plinky plunky droplets, marimba and bubbles. Dreamy lydian: I - II - vi - V
		.name = "Raindrop", .desc = "plinky plunky water", .bpm = 104, .tonic = 62,
		.mode = MODE_LYDIAN, .prog = {0, 1, 5, 4}, .sevenths = false,
		.delayTime = 0.433f, .delayFb = 0.45f, .delayWet = 0.35f, .revSize = 0.85f, .revWet = 0.35f,
		.palette = {0x9FE6F0, 0xB5F2DC, 0xB8C4FF, 0xDDF3FF}, .skyTop = 0x0E2F44, .skyBot = 0x2E7C8F,
		.patch = {
			{.wave=W_SINE, .a=0.001f, .d=0.28f, .s=0.0f, .r=0.25f, .pitchStart=0.55f, .pitchTime=0.035f,
			 .fmRatio=1.5f, .fmIndex=0.15f, .gain=0.45f},
			{.wave=W_SINE, .a=0.002f, .d=0.45f, .s=0.0f, .r=0.35f, .pitchStart=1.7f, .pitchTime=0.06f,
			 .gain=0.65f, .octave=-2},
			{.wave=W_SINE, .a=0.001f, .d=0.5f, .s=0.0f, .r=0.4f, .fmRatio=4.0f, .fmIndex=0.55f,
			 .gain=0.35f, .octave=1},
			{.wave=W_TRI, .a=0.02f, .d=0.5f, .s=0.3f, .r=0.6f, .pitchStart=0.7f, .pitchTime=0.12f,
			 .vibDepth=0.025f, .vibRate=8.0f, .cutoff=2000, .q=1.2f, .gain=0.22f},
		},
		.amb = {
			{.wave=W_TRI, .wave2=W_TRI, .detune=1.008f, .mix2=0.5f, .a=1.5f, .d=3.0f, .s=0.8f, .r=3.0f,
			 .vibDepth=0.008f, .vibRate=0.6f, .cutoff=1500, .fenv=500, .q=0.7f, .lfoRate=0.2f, .lfoDepth=700, .gain=0.12f},
			{.wave=W_SINE, .a=0.001f, .d=0.6f, .s=0.0f, .r=0.6f, .fmRatio=5.0f, .fmIndex=0.5f, .pitchStart=0.97f, .pitchTime=0.01f,
			 .gain=0.22f, .octave=1},
			{.wave=W_NOISE, .a=2.0f, .d=2.0f, .s=0.7f, .r=3.0f, .cutoff=700, .q=0.5f, .lfoRate=0.16f, .lfoDepth=550, .gain=0.07f},
		}
	},
	{ // MOON: sleepy lo-fi with jazzy sevenths. i7 - IV7 - VII7 - i7 (dorian)
		.name = "Moonbeam", .desc = "sleepy lo-fi glow", .bpm = 72, .tonic = 57,
		.mode = MODE_DORIAN, .prog = {0, 3, 6, 0}, .sevenths = true,
		.delayTime = 0.625f, .delayFb = 0.45f, .delayWet = 0.30f, .revSize = 0.9f, .revWet = 0.45f,
		.palette = {0xD6C8FF, 0xA7B8E8, 0xFFE7B3, 0xE6B8D8}, .skyTop = 0x141B33, .skyBot = 0x3B3F6B,
		.patch = {
			{.wave=W_TRI, .wave2=W_SINE, .detune=2.0f, .mix2=0.2f, .a=0.02f, .d=1.0f, .s=0.35f, .r=1.0f,
			 .vibDepth=0.006f, .vibRate=3.0f, .vibDelay=0.2f, .cutoff=1600, .fenv=800, .q=0.9f, .gain=0.38f},
			{.wave=W_SINE, .wave2=W_TRI, .detune=1.0f, .mix2=0.3f, .a=0.01f, .d=0.7f, .s=0.5f, .r=0.6f,
			 .gain=0.60f, .octave=-2},
			{.wave=W_SINE, .a=0.002f, .d=1.5f, .s=0.0f, .r=1.2f, .fmRatio=1.0f, .fmIndex=0.4f, .gain=0.32f},
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.01f, .mix2=0.5f, .a=0.7f, .d=1.5f, .s=0.7f, .r=2.0f,
			 .cutoff=550, .fenv=300, .q=1.0f, .gain=0.25f},
		},
		.amb = {
			{.wave=W_SAW, .wave2=W_SAW, .detune=1.006f, .mix2=0.5f, .a=2.5f, .d=3.0f, .s=0.85f, .r=4.0f,
			 .cutoff=380, .fenv=250, .q=0.8f, .lfoRate=0.06f, .lfoDepth=220, .gain=0.16f},
			{.wave=W_SINE, .wave2=W_SINE, .detune=4.0f, .mix2=0.12f, .a=0.002f, .d=1.8f, .s=0.0f, .r=1.6f,
			 .fmRatio=1.0f, .fmIndex=0.2f, .vibDepth=0.003f, .vibRate=5.5f, .gain=0.20f},
			{.wave=W_NOISE, .a=3.0f, .d=3.0f, .s=0.8f, .r=3.0f, .cutoff=4500, .q=1.2f, .lfoRate=0.03f, .lfoDepth=1500, .gain=0.025f},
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
	float ph1, ph2, phm, inc, vibPh, vibAmt, vibInc;
	float env, aInc, dK, rK;
	int stage, gate;
	float pitchMul, pitchK;
	float low, band, lfoPh;
	float gL, gR;
} Voice;
static Voice voices[MAX_VOICES];

typedef struct { int delay; const Patch* p; int midi, gate; float vel, pan; } Pending;
static Pending pend[MAX_PENDING];
static int npend;

static float sineTab[SINE_N];

// ping-pong echo
static float dlyL[DELAY_MAX], dlyR[DELAY_MAX];
static int dIdx;
static float dLpL, dLpR;

// small stereo reverb (Freeverb-style)
#define NCOMB 4
static const int combLen[2][NCOMB] = {{809, 861, 926, 983}, {826, 878, 943, 1000}};
static const int apLen[2][2] = {{403, 320}, {420, 337}};
static float combBuf[2][NCOMB][1024];
static int combIdx[2][NCOMB];
static float combLp[2][NCOMB];
static float apBuf[2][2][512];
static int apIdx[2][2];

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

static inline float frand(void) { return (rand() & 0xFFFF) / 65535.0f; }

// ---------------------------------------------------------------- synth
static inline float sinLook(float ph) {
	ph -= floorf(ph);
	return sineTab[(int)(ph * SINE_N) & (SINE_N - 1)];
}

static u32 noiseState = 0x12345678;
static inline float osc(int w, float ph) {
	if (w == W_NOISE) {
		noiseState ^= noiseState << 13; noiseState ^= noiseState >> 17; noiseState ^= noiseState << 5;
		return (s32)noiseState * (1.0f / 2147483648.0f);
	}
	ph -= floorf(ph);
	switch (w) {
		case W_SINE:   return sineTab[(int)(ph * SINE_N) & (SINE_N - 1)];
		case W_TRI:    return 4.0f * fabsf(ph - 0.5f) - 1.0f;
		case W_SQUARE: return ph < 0.5f ? 0.7f : -0.7f;
		case W_PULSE:  return ph < 0.25f ? 0.7f : -0.7f;
		case W_SAW:
		default:       return 2.0f * ph - 1.0f;
	}
}

static void noteOn(const Patch* p, int midi, int gateSamples, float vel, float pan) {
	Voice* v = NULL;
	for (int i = 0; i < MAX_VOICES; i++)
		if (!voices[i].on) { v = &voices[i]; break; }
	if (!v) { // steal the quietest voice, preferring ones already fading out
		float best = 1e9f;
		for (int i = 0; i < MAX_VOICES; i++) {
			float score = voices[i].env + (voices[i].stage < 2 ? 1.0f : 0.0f);
			if (score < best) { best = score; v = &voices[i]; }
		}
	}
	if (pan < -1) pan = -1;
	if (pan > 1) pan = 1;
	float a = (pan + 1.0f) * (PI_F / 4.0f);       // equal-power pan
	float freq = 440.0f * powf(2.0f, (midi - 69) / 12.0f);

	memset(v, 0, sizeof(*v));
	v->on = true;
	v->p = p;
	v->inc = freq / SAMPLE_RATE;
	v->vibPh = frand();
	v->lfoPh = frand();
	v->vibInc = p->vibDelay > 0 ? 1.0f / (p->vibDelay * SAMPLE_RATE) : 1.0f;
	v->aInc = 1.0f / (fmaxf(p->a, 0.001f) * SAMPLE_RATE);
	v->dK = expf(-4.0f / (fmaxf(p->d, 0.01f) * SAMPLE_RATE));
	v->rK = expf(-5.0f / (fmaxf(p->r, 0.01f) * SAMPLE_RATE));
	v->gate = gateSamples;
	v->pitchMul = p->pitchStart > 0 ? p->pitchStart : 1.0f;
	v->pitchK = p->pitchTime > 0 ? expf(-4.0f / (p->pitchTime * SAMPLE_RATE)) : 0.0f;
	v->gL = cosf(a) * vel * p->gain;
	v->gR = sinf(a) * vel * p->gain;
}

// Queue a note to start a little later (strums, sparkles, humanised timing).
static void schedule(int delay, const Patch* p, int midi, int gate, float vel, float pan) {
	if (delay <= 0) { noteOn(p, midi, gate, vel, pan); return; }
	if (npend >= MAX_PENDING) return;
	pend[npend++] = (Pending){delay, p, midi, gate, vel, pan};
}

static inline float renderVoice(Voice* v) {
	const Patch* p = v->p;
	float vib = 1.0f;
	if (p->vibDepth > 0) {
		if (v->vibAmt < 1.0f) v->vibAmt += v->vibInc;
		vib += p->vibDepth * v->vibAmt * sinLook(v->vibPh);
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

	if (p->cutoff > 0) { // resonant state-variable low-pass that opens with the envelope
		float fc = p->cutoff + p->fenv * v->env;
		if (p->lfoDepth > 0) {
			fc += p->lfoDepth * sinLook(v->lfoPh);
			v->lfoPh += p->lfoRate / SAMPLE_RATE;
			if (v->lfoPh >= 1) v->lfoPh -= 1;
			if (fc < 40) fc = 40;
		}
		float f = fc * (2.0f * PI_F / SAMPLE_RATE);
		if (f > 0.85f) f = 0.85f;
		v->low += f * v->band;
		float high = x - v->low - p->q * v->band;
		v->band += f * high;
		x = v->low;
	}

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
			if (v->env < 0.0003f) v->on = false;
			break;
	}
	if (v->stage < 2 && --v->gate <= 0) v->stage = 2;
	return x * v->env;
}

static inline float reverbCh(int ch, float in, float fb) {
	float out = 0;
	for (int k = 0; k < NCOMB; k++) {
		int i = combIdx[ch][k];
		float y = combBuf[ch][k][i];
		combLp[ch][k] = y * 0.7f + combLp[ch][k] * 0.3f;     // damping
		combBuf[ch][k][i] = in + combLp[ch][k] * fb;
		if (++i >= combLen[ch][k]) i = 0;
		combIdx[ch][k] = i;
		out += y;
	}
	for (int k = 0; k < 2; k++) {
		int i = apIdx[ch][k];
		float b = apBuf[ch][k][i];
		float o = b - out;
		apBuf[ch][k][i] = out + b * 0.5f;
		if (++i >= apLen[ch][k]) i = 0;
		apIdx[ch][k] = i;
		out = o;
	}
	return out * 0.25f;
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

// ---------------------------------------------------------------- music theory
static float stepSamples(void) {
	return SAMPLE_RATE * 60.0f / vibes[vibe].bpm / 2.0f;
}

static int degToMidi(const Vibe* V, int deg) {
	int o = deg >= 0 ? deg / 7 : -((6 - deg) / 7);
	return V->tonic + V->mode[deg - o * 7] + 12 * o;
}

static bool degIn(int deg, const int* set, int n) {
	int m = ((deg % 7) + 7) % 7;
	for (int i = 0; i < n; i++)
		if (set[i] == m) return true;
	return false;
}

static int snapDeg(int d, const int* set, int n) {
	for (int k = 0; k < 7; k++) {
		if (degIn(d + k, set, n)) return d + k;
		if (degIn(d - k, set, n)) return d - k;
	}
	return d;
}

#define DEG_RANGE 17   // about two and a half octaves from bottom to top of the screen

static int yToDeg(float y) {
	int d = (int)((1.0f - y / SCR_H) * DEG_RANGE);
	if (d < 0) d = 0;
	if (d >= DEG_RANGE) d = DEG_RANGE - 1;
	return d;
}

// The chord for the quarter of the screen that `col` is in, as scale degrees.
static int chordTones(int col, int* out) {
	const Vibe* V = &vibes[vibe];
	int r = V->prog[(col / (STEPS / 4)) & 3];
	int n = 0;
	out[n++] = r % 7;
	out[n++] = (r + 2) % 7;
	out[n++] = (r + 4) % 7;
	if (V->sevenths) out[n++] = (r + 6) % 7;
	return n;
}

// Which note a role plays for a line at height y in column col. Everything is
// snapped onto the current chord so all the lines mesh together.
static int noteFor(int role, int col, float y) {
	const Vibe* V = &vibes[vibe];
	int ct[4];
	int n = chordTones(col, ct);
	int d = yToDeg(y), dd;
	if (role == ROLE_LEAD) {        // chord tones plus the sweet 9th and 6th
		int set[6];
		for (int i = 0; i < n; i++) set[i] = ct[i];
		set[n] = (ct[0] + 1) % 7;
		set[n + 1] = (ct[0] + 5) % 7;
		dd = snapDeg(d, set, n + 2);
	} else if (role == ROLE_BASS) { // root or fifth
		int set[2] = {ct[0], ct[2]};
		dd = snapDeg(d, set, 2);
	} else {
		dd = snapDeg(d, ct, n);
	}
	return degToMidi(V, dd) + 12 * V->patch[role].octave;
}

// ---------------------------------------------------------------- reading the drawing
typedef struct { float y, ymin, ymax; } Cluster;

// Every separate place a line crosses a column. A loop crossed at its top,
// middle and bottom gives three clusters, so all three get played.
static int getClusters(int si, int col, Cluster* out, int max) {
	int x0 = col * COL_W, x1 = x0 + COL_W;
	float ys[96];
	int n = 0;
	const Stroke* s = &strokes[si];
	for (int i = s->start; i < s->start + s->count && n < 96; i++)
		if (pts[i].x >= x0 && pts[i].x < x1) ys[n++] = pts[i].y;
	if (!n) return 0;
	for (int i = 1; i < n; i++) { // insertion sort, n is small
		float t = ys[i];
		int j = i - 1;
		while (j >= 0 && ys[j] > t) { ys[j + 1] = ys[j]; j--; }
		ys[j + 1] = t;
	}
	int nc = 0;
	float sum = ys[0], lo = ys[0];
	int cnt = 1;
	for (int i = 1; i <= n; i++) {
		if (i == n || ys[i] - ys[i - 1] > 12.0f) {
			if (nc < max) out[nc++] = (Cluster){sum / cnt, lo, ys[i - 1]};
			if (i < n) { sum = ys[i]; lo = ys[i]; cnt = 1; }
		} else {
			sum += ys[i];
			cnt++;
		}
	}
	return nc;
}

static int findNear(const Cluster* c, int n, float y, float tol) {
	int best = -1;
	float bd = tol;
	for (int i = 0; i < n; i++) {
		float d = fabsf(c[i].y - y);
		if (d <= bd) { bd = d; best = i; }
	}
	return best;
}

// ---------------------------------------------------------------- soundscape
// A generative layer under the drawing: an evolving pad that re-voices itself
// differently every time, a mallet that wanders and ripples, and slow swells
// of filtered air. Driven by chance, so no two loops are quite the same.
static bool ambientOn = true;
static int malletDeg = 9;
static float malletMood = 0.5f;   // drifts over time: how busy the mallet feels

static void ambientStep(int col) {
	if (!ambientOn) return;
	const Vibe* V = &vibes[vibe];
	float ss = stepSamples();
	int barLen = STEPS / 4;
	int ct[4];
	int n = chordTones(col, ct);

	if (col % barLen == 0) {
		// --- pad: a fresh, random voicing of the chord, with colour notes
		int ext[7], ne = 0;
		for (int i = 0; i < n; i++) ext[ne++] = ct[i];
		if (frand() < 0.6f) ext[ne++] = (ct[0] + 1) % 7;      // add9
		if (frand() < 0.3f) ext[ne++] = (ct[0] + 3) % 7;      // sus4 / 11th shimmer
		int voices3 = 3 + (frand() < 0.5f);
		int gate = (int)(barLen * ss * (1.0f + 0.3f * frand()));
		schedule(rand() % 2000, &V->amb[AMB_PAD], degToMidi(V, ct[0]) - 12, gate, 0.9f, 0.0f);
		int d = ct[0] + 2 + rand() % 3;
		for (int k = 0; k < voices3; k++) {
			d = snapDeg(d, ext, ne);
			schedule(1500 + rand() % 9000, &V->amb[AMB_PAD], degToMidi(V, d), gate,
			         0.55f + 0.35f * frand(), frand() * 1.6f - 0.8f);
			d += 2 + rand() % 3;
		}
		// --- air: an occasional long breath of filtered noise
		if (frand() < 0.45f)
			schedule(rand() % 4000, &V->amb[AMB_AIR], 60, (int)(barLen * ss * (1.5f + frand())),
			         0.6f + 0.4f * frand(), frand() * 1.4f - 0.7f);
		malletMood += (frand() - 0.5f) * 0.4f;
		if (malletMood < 0.1f) malletMood = 0.1f;
		if (malletMood > 0.9f) malletMood = 0.9f;
	}

	// --- mallet: a wandering melody that rests, wanders and sometimes ripples
	float chance = 0.08f + 0.3f * malletMood + ((col & 1) ? 0.08f : 0.0f);
	if (frand() < chance) {
		int set[6], ns = 0;
		for (int i = 0; i < n; i++) set[ns++] = ct[i];
		set[ns++] = (ct[0] + 1) % 7;
		set[ns++] = (ct[0] + 5) % 7;
		int stepBy = (int)((frand() - 0.5f) * 6.0f);
		malletDeg += stepBy;
		if (malletDeg < 4) malletDeg += 5;
		if (malletDeg > 16) malletDeg -= 6;
		malletDeg = snapDeg(malletDeg, set, ns);
		const Patch* P = &V->amb[AMB_MALLET];
		int base = 12 * P->octave;
		float pan = frand() * 1.4f - 0.7f;
		int off = rand() % 400;
		schedule(off, P, degToMidi(V, malletDeg) + base, (int)(1.5f * ss), 0.35f + 0.45f * frand(), pan);
		if (frand() < 0.18f) {
			// a little ripple of 2-4 quick notes, up or down
			int dir = frand() < 0.6f ? 1 : -1;
			int count = 2 + rand() % 3;
			int d = malletDeg;
			int gap = (int)(ss * (frand() < 0.5f ? 0.25f : 0.5f));
			for (int k = 1; k <= count; k++) {
				d = snapDeg(d + dir * 2, set, ns);
				schedule(off + k * gap, P, degToMidi(V, d) + base, (int)ss,
				         (0.3f + 0.3f * frand()) * (1.0f - k * 0.12f), pan + dir * 0.15f * k);
			}
		}
		if (frand() < 0.07f) // a rare high glint, two octaves up
			schedule(off + (int)(ss * 0.75f), P, degToMidi(V, malletDeg) + base + 24, (int)ss, 0.18f, -pan);
	}
}

// ---------------------------------------------------------------- sequencer
static void triggerStep(int col) {
	ambientStep(col);
	const Vibe* V = &vibes[vibe];
	float ss = stepSamples();
	bool chordChange = (col % (STEPS / 4)) == 0;
	int sparkles = 0;

	for (int si = 0; si < nstrokes; si++) {
		int role = si % NUM_ROLES;
		const Patch* P = &V->patch[role];
		Cluster cl[8], prev[8];
		int n = getClusters(si, col, cl, 8);
		if (!n) continue;
		int np = col > 0 ? getClusters(si, col - 1, prev, 8) : 0;
		float pan = ((si * 7) % 5 - 2) * 0.2f;     // spread lines across the stereo field

		for (int c = 0; c < n; c++) {
			float y = cl[c].y;
			int midi = noteFor(role, col, y);
			int p = findNear(prev, np, y, 12.0f);
			int jitter = rand() % 64;                  // tiny human timing wobble
			float vel = 0.8f + 0.2f * frand();
			bool started = true;

			if (role == ROLE_LEAD || role == ROLE_PAD) {
				// A line that just carries on holds its note instead of re-plucking.
				bool continues = p >= 0 && (role == ROLE_PAD ? !chordChange
				                                              : noteFor(role, col - 1, prev[p].y) == midi);
				if (continues) { started = false; }
				else {
					int len = 1;
					float ty = y;
					while (col + len < STEPS) {
						if (role == ROLE_PAD && ((col + len) % (STEPS / 4)) == 0) break;
						Cluster nx[8];
						int nn = getClusters(si, col + len, nx, 8);
						int j = findNear(nx, nn, ty, 12.0f);
						if (j < 0) break;
						if (role == ROLE_LEAD && noteFor(role, col + len, nx[j].y) != midi) break;
						ty = nx[j].y;
						len++;
					}
					int gate = (int)(len * ss + 0.25f * ss);   // a little overlap into the next note
					if (role == ROLE_PAD) {
						// a soft three-note chord, spread wide
						int ct[4];
						int nct = chordTones(col, ct);
						int d0 = snapDeg(yToDeg(y), ct, nct);
						int d1 = snapDeg(d0 + 2, ct, nct);
						int d2 = snapDeg(d1 + 2, ct, nct);
						int oct = 12 * P->octave;
						schedule(jitter, P, degToMidi(V, d0) + oct, gate, vel * 0.8f, pan - 0.5f);
						schedule(jitter + 90, P, degToMidi(V, d1) + oct, gate, vel * 0.7f, pan);
						schedule(jitter + 180, P, degToMidi(V, d2) + oct, gate, vel * 0.7f, pan + 0.5f);
					} else {
						schedule(jitter, P, midi, gate, vel, pan);
					}
				}
			} else if (role == ROLE_BASS) {
				// bass re-strikes on the beat, holds through the off-beats
				bool onBeat = (col % 2) == 0;
				if (p >= 0 && !onBeat && noteFor(role, col - 1, prev[p].y) == midi) started = false;
				else schedule(jitter, P, midi, (int)(2.2f * ss), vel, pan * 0.3f);
			} else { // PLUCK
				float span = cl[c].ymax - cl[c].ymin;
				if (span > 28.0f) {
					// a steep stroke inside one column: strum up through the chord
					int ct[4];
					int nct = chordTones(col, ct);
					int dLo = snapDeg(yToDeg(cl[c].ymax), ct, nct);
					int dHi = yToDeg(cl[c].ymin);
					int k = 0;
					for (int d = dLo; d <= dHi && k < 6; d = snapDeg(d + 2, ct, nct), k++)
						schedule(jitter + k * 900, P, degToMidi(V, d) + 12 * P->octave,
						         (int)(2.0f * ss), vel * (1.0f - k * 0.08f), pan + (k & 1 ? 0.3f : -0.3f));
				} else {
					schedule(jitter, P, midi, (int)(2.0f * ss), vel, pan);
					// a quiet sparkle an octave up, half a step later
					if (sparkles < 3) {
						schedule(jitter + (int)(ss * 0.5f), P, midi + 12, (int)ss, vel * 0.3f, -pan);
						sparkles++;
					}
				}
			}
			if (started) spawnParticle(col * COL_W + COL_W / 2, y, V->palette[role]);
		}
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
		for (int k = 0; k < npend; k++) {
			if (--pend[k].delay <= 0) {
				Pending q = pend[k];
				pend[k] = pend[--npend];
				k--;
				noteOn(q.p, q.midi, q.gate, q.vel, q.pan);
			}
		}

		float L = 0, R = 0;
		for (int k = 0; k < MAX_VOICES; k++) {
			Voice* v = &voices[k];
			if (!v->on) continue;
			float x = renderVoice(v);
			L += x * v->gL;
			R += x * v->gR;
		}

		// ping-pong echo: bounces left, right, left...
		float eL = dlyL[dIdx], eR = dlyR[dIdx];
		dLpL += 0.4f * (eL - dLpL);
		dLpR += 0.4f * (eR - dLpR);
		dlyL[dIdx] = (L + R) * 0.5f + dLpR * V->delayFb;
		dlyR[dIdx] = dLpL * V->delayFb;
		if (++dIdx >= dlen) dIdx = 0;

		float wetL = L + eL * V->delayWet, wetR = R + eR * V->delayWet;
		float rin = (wetL + wetR) * 0.5f;
		float rvL = reverbCh(0, rin, V->revSize), rvR = reverbCh(1, rin, V->revSize);

		float mL = (wetL + rvL * V->revWet) * 0.5f;
		float mR = (wetR + rvR * V->revWet) * 0.5f;
		if (mL > 1.0f) mL = 1.0f; else if (mL < -1.0f) mL = -1.0f; else mL = mL * (1.5f - 0.5f * mL * mL);
		if (mR > 1.0f) mR = 1.0f; else if (mR < -1.0f) mR = -1.0f; else mR = mR * (1.5f - 0.5f * mR * mR);
		out[2 * i] = (s16)(mL * 30000.0f);
		out[2 * i + 1] = (s16)(mR * 30000.0f);
	}
}

static bool audioInit(void) {
	if (R_FAILED(ndspInit())) return false;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspChnReset(0);
	ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
	ndspChnSetRate(0, SAMPLE_RATE);
	ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
	float mix[12] = {0};
	mix[0] = mix[1] = 1.0f;
	ndspChnSetMix(0, mix);

	audioMem = (s16*)linearAlloc(BUF_SAMPLES * NUM_BUFS * 2 * sizeof(s16));
	if (!audioMem) { ndspExit(); return false; }
	memset(waveBuf, 0, sizeof(waveBuf));
	for (int i = 0; i < NUM_BUFS; i++) {
		waveBuf[i].data_vaddr = &audioMem[i * BUF_SAMPLES * 2];
		waveBuf[i].nsamples = BUF_SAMPLES;
		fillAudio(waveBuf[i].data_pcm16, BUF_SAMPLES);
		DSP_FlushDataCache(waveBuf[i].data_pcm16, BUF_SAMPLES * 2 * sizeof(s16));
		ndspChnWaveBufAdd(0, &waveBuf[i]);
	}
	return true;
}

static void audioPump(void) {
	for (int i = 0; i < NUM_BUFS; i++) {
		if (waveBuf[i].status != NDSP_WBUF_DONE) continue;
		fillAudio(waveBuf[i].data_pcm16, BUF_SAMPLES);
		DSP_FlushDataCache(waveBuf[i].data_pcm16, BUF_SAMPLES * 2 * sizeof(s16));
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
	drawText(tbuf, "L/R vibe  X hide  SELECT soundscape  B undo  Y clear",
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
	npend = 0;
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
	osSetSpeedupEnable(true);   // full New 3DS speed for the synth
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
		if (down & KEY_SELECT) ambientOn = !ambientOn;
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
