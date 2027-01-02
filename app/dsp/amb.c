/* GALUN v1.0 - 4-Track 6-Engine Vocal Granular/Stretch/Tape Workstation (Pure 16-bit PCM) */
#include "amb.h"
#include "fastmath.h"
#include "galun_samples.h"

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
const char *const EN_MODE_NAME[EN_NMODES] = {"Chromatic", "Dorian", "Phrygian", "Lydian", "Mixolyd.", "Aeolian", "Pent maj", "Pent min"};
const uint16_t EN_MODE_POOL[EN_NMODES] = {0x0FFF, 0x0AD5, 0x05AB, 0x0D55, 0x06D5, 0x05AD, 0x0295, 0x04A9};
const uint8_t EN_LOOP_LEN[EN_NLOOP] = {13, 17, 23, 29};
const uint8_t EN_DRUM_N[EN_NDRUM] = {16, 12, 7};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"K1", 0, 100, 50},         {"K2", 0, 100, 45},         {"K3", 0, 100, 50},         {"K4", 0, 100, 30},
    {"Atk", 0, 100, 2},         {"Dec", 0, 100, 40},        {"Sus", 0, 100, 100},       {"Rel", 0, 100, 20},
    {"Chorus", 0, 100, 0},      {"Filter", 0, 100, 50},     {"Delay", 0, 100, 0},       {"Reverb", 0, 100, 0},
    {"Satur", 0, 100, 0},       {"Crush", 0, 100, 0},       {"RingMod", 0, 100, 0},     {"LFO_FX", 0, 100, 0},
    {"Tune", -50, 50, 0},       {"MIDI out", 0, 1, 1},      {"BPM", 60, 180, 108},      {"Root", 0, 11, 0},
    {"Mode", 0, EN_NMODES - 1, 0}, {"Octave", -2, 2, 0},    {"ArpRate", 0, 4, 0},       {"ArpPat", 0, 4, 0},
    {"ArpGate", 10, 100, 75},   {"ArpOct", 1, 3, 1},        {"LFO_Wave", 0, 3, 0},      {"ActiveTrk", 0, 3, 0},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }

const char *const GALUN_ENG_NAME[6] = {"GRAIN", "STRETCH", "LOOP", "SLICE", "SCRATCH", "CHOIR"};
const char *const GALUN_SYNC_NAME[3] = {"1 BAR", "1/4", "FREE"};

typedef struct {
    uint8_t sample;
    uint8_t engine;     /* 0:GRAIN, 1:STRETCH, 2:LOOP, 3:SLICE, 4:RESO, 5:WAVE */
    uint8_t sync;       /* 0:1 BAR, 1:1/4, 2:FREE */
    uint8_t mute;
    int8_t scan;        /* -100 .. +100 */
    int8_t pitch_semi;  /* -24 .. +24 */
    int8_t pitch_cents; /* -50 .. +50 */
    int8_t pan;         /* -50 .. +50 */
    uint8_t vol;        /* 0 .. 100 */
    uint8_t k[4];
    uint8_t k_eng[6][4];
    uint8_t env[4];     /* A, D, S, R */
    uint8_t lfo_spd;    /* 0 .. 100 */
    uint8_t lfo_amt;    /* 0 .. 100 */
    /* Sequencer & ARP */
    int8_t seq_notes[16];
    uint8_t seq_len;
    uint8_t seq_step;
    uint8_t seq_on;
    uint8_t arp_on;
    /* Runtime DSP state */
    float pos;
    float phase;
    float env_val;
    int env_stage;      /* 0:off, 1:A, 2:D, 3:S, 4:R */
    float lfo_phase;
    float lfo_sh;
    float reso_buf[256];
    uint8_t reso_wr;
    float reso_lp;
} galun_track_t;

#define NTRK 4
#define MAX_GRAINS 8
typedef struct { uint8_t trk, active; float pos, speed, phase, inc, pan; } grain_t;

static galun_track_t T[NTRK];
static grain_t grains[MAX_GRAINS];
static uint32_t grain_cnt = 0, rng_s = 0x9E3779B9u;
static int16_t P[P_NPARAMS];
static int active_key = -1;
static uint8_t seq_rec_mode = 0;
static uint32_t held_keys_mask = 0;
static uint32_t clock_samples = 0;

#define CHO_LEN 1024u
#define CHO_MASK (CHO_LEN - 1u)
static float cho_l[CHO_LEN], cho_r[CHO_LEN];
static uint32_t cho_wr = 0;
static float cho_lfo = 0.0f;

#define DLY_LEN 32768u
#define DLY_MASK (DLY_LEN - 1u)
static float dly_l[DLY_LEN], dly_r[DLY_LEN];
static uint32_t dly_wr = 0;
static float lp_l = 0.0f, lp_r = 0.0f, hp_l = 0.0f, hp_r = 0.0f;
static float ring_phase = 0.0f, fx_lfo_phase = 0.0f;

volatile uint8_t en_playing = 0, en_frozen = 0, en_ext = 0;
volatile uint8_t en_chord[EN_NPAD] = {60, 64, 67, 71};
volatile uint8_t en_chord_root = 0, en_chord_n = 4, en_pulse_rest = 0;
volatile float en_drift = 0.0f, en_pad_level = 0.0f, en_bass_level = 0.0f, en_arc = 0.0f;
volatile uint8_t en_loop_pos[EN_NLOOP] = {0};
volatile int8_t en_loop_note[EN_NLOOP][EN_LOOP_MAX];
volatile float en_loop_glow[EN_NLOOP] = {0};
volatile uint8_t en_drum_pos[EN_NDRUM] = {0};
volatile uint32_t en_drum_pat[EN_NDRUM] = {0};
volatile float en_drum_glow[EN_NDRUM] = {0};
volatile uint32_t en_bars = 0;
volatile uint8_t en_pad_note[EN_NPAD] = {60, 64, 67, 71};
volatile float en_pad_amp[EN_NPAD] = {0};

static inline uint32_t xorshift(void) { uint32_t x = rng_s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return rng_s = x; }
static inline float rand_f(void) { return (float)(xorshift() & 0xFFFFu) * (1.0f / 65536.0f); }

/* UI bridge helpers exposed to ui.c */
int galun_get_trk(void) { return P[P_HATS] & 3; }
void galun_set_trk(int idx) {
    idx &= 3;
    P[P_HATS] = (int16_t)idx;
    for (int i = 0; i < 4; i++) {
        P[P_PAD + i] = T[idx].k[i];
        P[P_DENSITY + i] = T[idx].env[i];
    }
}
const char *galun_trk_eng_name(int t) { return GALUN_ENG_NAME[T[t & 3].engine % 6]; }
const char *galun_trk_smp_name(int t) { return GALUN_META[T[t & 3].sample % GALUN_NUM_SAMPLES].name; }
const char *galun_trk_sync_name(int t) { return GALUN_SYNC_NAME[T[t & 3].sync % 3]; }
int galun_trk_sample(int t) { return T[t & 3].sample % GALUN_NUM_SAMPLES; }
int galun_trk_engine(int t) { return T[t & 3].engine % 6; }
int galun_trk_mute(int t) { return T[t & 3].mute; }
int galun_trk_scan(int t) { return T[t & 3].scan; }
int galun_trk_pitch(int t) { return T[t & 3].pitch_semi; }
int galun_trk_vol(int t) { return T[t & 3].vol; }
int galun_trk_pan(int t) { return T[t & 3].pan; }
int galun_trk_lfo_spd(int t) { return T[t & 3].lfo_spd; }
int galun_trk_lfo_amt(int t) { return T[t & 3].lfo_amt; }
int galun_is_seq_rec(void) { return seq_rec_mode; }
int galun_trk_seq_on(int t) { return T[t & 3].seq_on; }
int galun_trk_arp_on(int t) { return T[t & 3].arp_on; }
float galun_trk_pos_norm(int t) {
    t &= 3;
    uint32_t ns = GALUN_META[T[t].sample % GALUN_NUM_SAMPLES].num_samples;
    if (!ns) return 0.0f;
    if (T[t].engine == 0 || T[t].engine == 1) {
        float p = (float)T[t].k[0] * 0.01f * (float)ns + T[t].pos;
        while (p >= (float)ns) p -= (float)ns;
        while (p < 0.0f) p += (float)ns;
        return p / (float)ns;
    }
    return T[t].pos / (float)ns;
}
void galun_trk_cycle_eng(int t, int dir) {
    t &= 3;
    for (int j = 0; j < 4; j++) T[t].k_eng[T[t].engine][j] = T[t].k[j];
    for(int j=0;j<4;j++)T[t].k_eng[T[t].engine][j]=T[t].k[j];T[t].engine=(uint8_t)((T[t].engine+(dir>=0?1:5))%6);for(int j=0;j<4;j++){T[t].k[j]=T[t].k_eng[T[t].engine][j];if(t==galun_get_trk())P[P_PAD+j]=T[t].k[j];}
    for (int j = 0; j < 4; j++) { T[t].k[j] = T[t].k_eng[T[t].engine][j]; if (t == galun_get_trk()) P[P_PAD + j] = T[t].k[j]; }
}
int galun_trk_kval(int t, int idx) { return T[t & 3].k[idx & 3]; }
static uint8_t FX_SEL = 0;
static uint8_t FX_PAR[8][4] = {{50,15,0,0},{50,45,65,0},{65,60,50,0},{35,50,75,0},{40,55,50,0},{65,50,70,0},{35,50,20,0},{30,55,40,0}};
int galun_is_playing(void) { return en_playing ? 1 : 0; }
void galun_toggle_play(void) { en_play(!en_playing); }
int galun_fx_get_sel(void) { return FX_SEL & 7; }
void galun_fx_adj_sel(int d) { FX_SEL = (uint8_t)((FX_SEL + (d >= 0 ? 1 : 7)) & 7); }
int galun_fx_get_val(int slot, int k) { return FX_PAR[slot & 7][k & 3]; }
static uint8_t FX_ON[8] = {0}, FX_MEM_MIX[8] = {65,50,50,55,60,50,50,55};
void galun_fx_set_val(int slot, int k, int v) { if (v < 0) v = 0; if (v > 100) v = 100; FX_PAR[slot & 7][k & 3] = (uint8_t)v; if ((k & 3) == 3) { FX_ON[slot & 7] = (v > 2) ? 1 : 0; if (v > 2) FX_MEM_MIX[slot & 7] = (uint8_t)v; } }
int galun_fx_is_active(int slot) { return FX_ON[slot & 7]; }
void galun_fx_toggle(int slot) {
    slot &= 7;
    if (FX_ON[slot]) { FX_ON[slot] = 0; if (FX_PAR[slot][3] > 2) FX_MEM_MIX[slot] = FX_PAR[slot][3]; FX_PAR[slot][3] = 0; }
    else { FX_ON[slot] = 1; if (FX_PAR[slot][3] <= 2) FX_PAR[slot][3] = FX_MEM_MIX[slot]; }
}

void galun_trk_cycle_smp(int t, int dir) {
    t &= 3;
    T[t].sample = (uint8_t)((T[t].sample + (dir >= 0 ? 1 : (GALUN_NUM_SAMPLES - 1))) % GALUN_NUM_SAMPLES);
    T[t].pos = 0.0f;
}
void galun_trk_adj_scan(int t, int delta) {
    t &= 3;
    int v = (int)T[t].scan + delta * 5;
    if (v > 100) v = 100;
    if (v < -100) v = -100;
    T[t].scan = (int8_t)v;
}
void galun_trk_reset_scan(int t) { T[t & 3].scan = 0; }
void galun_trk_adj_pitch(int t, int semi, int cents) {
    t &= 3;
    int s = (int)T[t].pitch_semi + semi;
    int c = (int)T[t].pitch_cents + cents;
    while (c >= 50) { c -= 100; s++; }
    while (c <= -50) { c += 100; s--; }
    if (s > 24) s = 24;
    if (s < -24) s = -24;
    T[t].pitch_semi = (int8_t)s;
    T[t].pitch_cents = (int8_t)c;
}
void galun_trk_toggle_mute(int t) { T[t & 3].mute ^= 1u; }
void galun_trk_cycle_sync(int t) { T[t & 3].sync = (uint8_t)((T[t & 3].sync + 1u) % 3u); }
void galun_trk_set_vol(int t, int v) { T[t & 3].vol = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v)); }
void galun_trk_set_pan(int t, int v) { T[t & 3].pan = (int8_t)(v < -50 ? -50 : (v > 50 ? 50 : v)); }
void galun_trk_set_lfo_spd(int t, int v) { T[t & 3].lfo_spd = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v)); }
void galun_trk_set_lfo_amt(int t, int v) { T[t & 3].lfo_amt = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v)); }
void galun_toggle_arp(int t) { T[t & 3].arp_on ^= 1u; }
void galun_toggle_seq(int t) { T[t & 3].seq_on ^= 1u; T[t & 3].seq_step = 0; }
void galun_start_seq_rec(int t) {
    t &= 3;
    seq_rec_mode ^= 1u;
    if (seq_rec_mode) { T[t].seq_len = 0; T[t].seq_step = 0; T[t].seq_on = 1; }
}

static const struct { const char *name; int8_t v[P_NPARAMS]; } PIECES[EN_NPIECES] = {
    {"GalunInit", {0, 100, 50, 0, 2, 40, 100, 20, 0, 50, 0, 0, 0, 0, 0, 0, 0, 1, 108, 0, 0, 0, 0, 0, 75, 1, 0, 0}},
    {"GrainVox",  {40, 60, 65, 45, 20, 50, 100, 45, 35, 50, 20, 30, 0, 0, 0, 0, 0, 1, 106, 0, 0, 0, 0, 0, 75, 1, 0, 1}},
    {"TapeBeat",  {0, 100, 75, 0, 0, 50, 100, 10, 0, 50, 0, 0, 25, 0, 0, 0, 0, 1, 108, 0, 0, 0, 0, 0, 75, 1, 0, 0}},
    {"OperaStr",  {30, 25, 70, 65, 30, 60, 100, 55, 50, 50, 30, 45, 0, 0, 0, 0, 0, 1, 117, 0, 0, 0, 0, 0, 75, 1, 0, 2}},
    {"MeatCrush", {0, 75, 75, 40, 0, 30, 100, 15, 0, 45, 15, 10, 65, 45, 20, 0, 0, 1, 70, 0, 0, 0, 0, 0, 75, 1, 0, 0}},
    {"MelloNote", {20, 50, 60, 50, 15, 40, 100, 35, 40, 50, 25, 35, 0, 0, 0, 0, 0, 1, 90, 0, 0, 0, 0, 0, 75, 1, 0, 3}},
    {"SliceIDM",  {50, 60, 35, 50, 0, 25, 80, 10, 15, 55, 20, 15, 20, 15, 0, 0, 0, 1, 108, 0, 0, 0, 2, 3, 60, 2, 3, 0}},
    {"ResoString",{45, 80, 70, 35, 5, 50, 90, 40, 30, 50, 25, 40, 0, 0, 0, 0, 0, 1, 100, 0, 0, 0, 0, 0, 75, 1, 0, 2}},
};

const char *en_piece_name(int i) { return PIECES[(unsigned)i < EN_NPIECES ? i : 0].name; }
void en_piece(int i, int16_t *par, uint16_t *pool) {
    i = (unsigned)i < EN_NPIECES ? i : 0;
    for (int p = 0; p < P_NPARAMS; p++) par[p] = PIECES[i].v[p];
    *pool = 0x0FFF;
}

static char *itoa_s(int v, char *b) {
    char t[8]; int n = 0, neg = v < 0;
    if (neg) v = -v;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 6);
    if (neg) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0; return b;
}

void en_param_text(int i, int v, char *buf) {
    if (i == P_PADTONE) {
        const char *wn[4] = {"Sine", "Tri", "Saw", "S&H"};
        const char *s = wn[(unsigned)v & 3u];
        int k = 0; while (s[k]) { buf[k] = s[k]; k++; } buf[k] = 0; return;
    }
    if (i == P_BASSOCT) {
        const char *rn[5] = {"1/4", "1/8", "1/16", "1/32", "1/8T"};
        const char *s = rn[(unsigned)v % 6u];
        int k = 0; while (s[k]) { buf[k] = s[k]; k++; } buf[k] = 0; return;
    }
    itoa_s(v, buf);
}

void en_init(void) {
    for (int i = 0; i < P_NPARAMS; i++) P[i] = PARAMS[i].def;
    for (int t = 0; t < NTRK; t++) {
        T[t].sample = (uint8_t)(t % GALUN_NUM_SAMPLES);
        T[t].engine = (t == 0) ? 2u : (t == 1 ? 0u : (t == 2 ? 1u : 3u));
        T[t].sync = 2u;
        T[t].mute = (t == 0) ? 0u : 1u;
        T[t].scan = (T[t].engine == 2) ? 50 : 0;
        T[t].pitch_semi = 0; T[t].pitch_cents = 0; T[t].pan = 0;
        T[t].vol = 90;
                uint8_t dk[6][4]={{35,45,65,30},{20,30,65,50},{0,100,50,0},{50,50,75,0},{45,60,0,30},{50,45,35,60}};for(int e=0;e<6;e++)for(int j=0;j<4;j++)T[t].k_eng[e][j]=dk[e][j];for(int j=0;j<4;j++)T[t].k[j]=dk[T[t].engine][j];
        uint8_t def_k[6][4] = {
            {35, 45, 65, 30},  /* 0: GRAIN (Pos, Size, Dens, Spray) */
            {20, 30, 65, 50},  /* 1: STRETCH (Pos, Time, Smth, Shim) */
            {0, 100, 50, 0},   /* 2: LOOP (Strt, Len, Spd, Wow) */
            {50, 50, 75, 0},   /* 3: SLICE (Slce, Prob, Dec, Stut) */
            {60, 75, 65, 35},  /* 4: RESO (Exc, Dec, Damp, Chrd) */
            {25, 40, 20, 30},  /* 5: WAVE (Pos, Mrph, Fold, Sub) */
        };
        for (int e = 0; e < 6; e++) for (int j = 0; j < 4; j++) T[t].k_eng[e][j] = def_k[e][j];
        for (int j = 0; j < 4; j++) T[t].k[j] = T[t].k_eng[T[t].engine][j];
        T[t].env[0] = 2; T[t].env[1] = 40; T[t].env[2] = 100; T[t].env[3] = 20;
        T[t].lfo_spd = 25; T[t].lfo_amt = 0;
        T[t].seq_len = 0; T[t].seq_step = 0; T[t].seq_on = 0; T[t].arp_on = 0;
        for (int s = 0; s < 16; s++) T[t].seq_notes[s] = 0;
        T[t].pos = 0.0f; T[t].phase = 0.0f; T[t].env_val = 1.0f; T[t].env_stage = 3;
        T[t].lfo_phase = 0.0f; T[t].lfo_sh = 0.0f; T[t].reso_wr = 0; T[t].reso_lp = 0.0f;
        for (int r = 0; r < 256; r++) T[t].reso_buf[r] = 0.0f;
    }
    T[1].sample = (uint8_t)(GALUN_NUM_SAMPLES > 6 ? 6 : 1);
    T[1].k[0] = 35; T[1].k[1] = 45; T[1].k[2] = 60; T[1].k[3] = 30; T[1].scan = 0;
    T[2].sample = (uint8_t)(GALUN_NUM_SAMPLES > 5 ? 5 : 2);
    T[2].k[0] = 20; T[2].k[1] = 25; T[2].k[2] = 65; T[2].k[3] = 50; T[2].scan = 0;
    for (int g = 0; g < MAX_GRAINS; g++) grains[g].active = 0;
    for (uint32_t i = 0; i < CHO_LEN; i++) { cho_l[i] = 0.0f; cho_r[i] = 0.0f; }
    for (uint32_t i = 0; i < DLY_LEN; i++) { dly_l[i] = 0.0f; dly_r[i] = 0.0f; }
    galun_set_trk(0);
    en_playing = 0; en_frozen = 0; active_key = -1; held_keys_mask = 0;
}

void en_set(int param, int value) {
    if (param < 0 || param >= P_NPARAMS) return;
    P[param] = (int16_t)value;
    int trk = galun_get_trk();
    if (param >= P_PAD && param <= P_PULSE) { T[trk].k[param - P_PAD] = (uint8_t)value; T[trk].k_eng[T[trk].engine][param - P_PAD] = (uint8_t)value; if (param == P_PAD && (T[trk].engine == 0 || T[trk].engine == 1)) T[trk].pos = 0.0f; }
    if (param >= P_DENSITY && param <= P_HITS) T[trk].env[param - P_DENSITY] = (uint8_t)value;
}

void en_pool(uint32_t pool) {
    if (en_bars < 110u) { active_key = -1; held_keys_mask = 0; return; }
    held_keys_mask = pool & 0x07FFFFFFu;
    int found = -1;
    for (int k = 26; k >= 0; k--) {
        if (pool & (1u << k)) { found = k; break; }
    }
    if (found >= 0 && found != active_key) {
        int trk = galun_get_trk();
        uint32_t ns = GALUN_META[T[trk].sample % GALUN_NUM_SAMPLES].num_samples;
        if (T[trk].engine == 3) {
            int slices = (T[trk].engine == 5) ? 16 : (4 + (T[trk].k[0] * 12) / 100);
            T[trk].pos = (float)((found % slices) * (ns / (uint32_t)slices));
        } else {
            T[trk].pitch_semi = (int8_t)(found - 7); /* Key 0 (F) = -7, Key 7 (C) = 0 native pitch! */
            if (T[trk].engine == 2) {
                float st = (float)T[trk].k[0] * 0.01f * (float)ns;
                float ln = (float)(T[trk].k[1] < 2 ? 2 : T[trk].k[1]) * 0.01f * (float)ns;
                T[trk].pos = (T[trk].scan < 0) ? (st + ln - 1.0f) : st;
            }
        }
        T[trk].env_stage = 1; T[trk].env_val = 1.0f;
        if (seq_rec_mode && T[trk].seq_len < 16) {
            T[trk].seq_notes[T[trk].seq_len++] = (int8_t)(found - 7);
        }
    }
    active_key = found;
}

void en_play(int on) {
    en_playing = (uint8_t)(on ? 1 : 0); if (!en_playing) { active_key = -1; held_keys_mask = 0; }
    if (en_playing) {
        clock_samples = 0;
        for (int t = 0; t < NTRK; t++) { T[t].pos = 0.0f; T[t].seq_step = 0; }
    }
}
void en_next(void) { galun_trk_cycle_eng(galun_get_trk(), 1); }
void en_freeze(int on) { en_frozen = (uint8_t)(on ? 1 : 0); }
void en_seed(uint32_t s) { if (s) rng_s ^= s; }
void en_panic(void) { en_playing = 0; }
void en_regrow(void) { for (int t = 0; t < NTRK; t++) T[t].pos = 0.0f; }
void en_clock(int msg) { if (msg == EN_CLK_STOP) { en_playing = 0; active_key = -1; } }
uint32_t en_euclid(int k, int n, int rot) { (void)k; (void)n; (void)rot; return 0x5555u; }
int en_scale(uint32_t pool, int *steps) { int c = 0; for (int i = 0; i < 12; i++) if (pool & (1u << i)) steps[c++] = i; return c; }
int en_chord_tones(uint32_t pool, int root, int deg, int *pcs) { (void)pool; (void)deg; pcs[0] = root % 12; pcs[1] = (root + 4) % 12; pcs[2] = (root + 7) % 12; return 3; }
void en_voice_lead(const int *from, const int *pcs, int ntones, int *to, int lo, int hi) { (void)from; (void)lo; (void)hi; for (int i = 0; i < EN_NPAD; i++) to[i] = 60 + pcs[i % ntones]; }
const char *en_chord_name(const int *pcs, int n, char *buf) { (void)n; const char *nm = EN_NOTE_NAME[pcs[0] % 12]; int i = 0; while (nm[i]) { buf[i] = nm[i]; i++; } buf[i] = 0; return buf; }

static inline float unpack_12(uint32_t base_off, uint32_t idx) {
    uint32_t p = base_off + (idx >> 1) * 3u;
    int32_t v = (idx & 1u) == 0u
        ? ((int32_t)GALUN_PCM12[p] | (((int32_t)GALUN_PCM12[p + 1u] & 0x0F) << 8))
        : (((int32_t)GALUN_PCM12[p + 1u] >> 4) | ((int32_t)GALUN_PCM12[p + 2u] << 4));
    if (v & 0x800) v -= 4096;
    return (float)v * (1.0f / 2048.0f);
}
static inline float read_pcm_lerp(int s_idx, float pos) {
    const galun_sample_meta_t *m = &GALUN_META[s_idx % GALUN_NUM_SAMPLES];
    if (m->num_samples == 0) return 0.0f;
    while (pos < 0.0f) pos += (float)m->num_samples;
    while (pos >= (float)m->num_samples) pos -= (float)m->num_samples;
    uint32_t i0 = (uint32_t)pos, i1 = (i0 + 1u < m->num_samples) ? (i0 + 1u) : 0u;
    float frac = pos - (float)i0;
    return unpack_12(m->offset, i0) + (unpack_12(m->offset, i1) - unpack_12(m->offset, i0)) * frac;
}
void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12) {
    float master_g = (float)gain_q12 * (1.0f / 4096.0f) * 8388607.0f;
    float bpm = (float)P[P_TEMPO];
    uint32_t samples_per_beat = (uint32_t)(44100.0f * 60.0f / bpm);
    uint32_t samples_per_bar = samples_per_beat * 4u;
    uint32_t tick16 = samples_per_beat >> 2;

    float cho_amt = (float)FX_PAR[3][3] * 0.01f;
    float flt_val = (float)P[P_ETIME] * 0.01f;
    float dly_amt = (float)FX_PAR[1][3] * 0.01f;
    float rev_amt = (float)FX_PAR[2][3] * 0.01f;
    float sat_amt = (float)FX_PAR[4][3] * 0.01f;
    float crush_amt = (float)FX_PAR[5][3] * 0.01f;
    float ring_amt = (float)FX_PAR[6][3] * 0.01f;
    float fx_lfo_amt = (float)FX_PAR[7][3] * 0.01f;
    int lfo_wave = P[P_PADTONE] & 3;

    for (uint32_t i = 0; i < n; i++) {
        int live_hold = (en_playing || active_key >= 0); if (!live_hold) { out_lr[i * 2u] = 0; out_lr[i * 2u + 1u] = 0; continue; }

        clock_samples++;
        int bar_trig = (clock_samples % samples_per_bar) == 0u;
        int beat_trig = (clock_samples % samples_per_beat) == 0u;
        int step_trig = (tick16 > 0) && ((clock_samples % tick16) == 0u);

        float sum_l = 0.0f, sum_r = 0.0f;

        for (int t = 0; t < NTRK; t++) {
            galun_track_t *tr = &T[t];
            if (tr->mute || tr->vol == 0) continue;

            if (step_trig) {
                if (tr->seq_on && tr->seq_len > 0 && !seq_rec_mode) {
                    tr->pitch_semi = tr->seq_notes[tr->seq_step % tr->seq_len];
                    tr->seq_step = (uint8_t)((tr->seq_step + 1u) % tr->seq_len);
                } else if (tr->arp_on && held_keys_mask != 0) {
                    int notes[12], nc = 0;
                    for (int k = 0; k < 12; k++) if (held_keys_mask & (1u << k)) notes[nc++] = k;
                    if (nc > 0) {
                        int oct = (tr->seq_step / nc) % (P[P_FIFTH] > 0 ? P[P_FIFTH] : 1);
                        tr->pitch_semi = (int8_t)(notes[tr->seq_step % nc] + oct * 12);
                        tr->seq_step++;
                    }
                }
            }

            const galun_sample_meta_t *m = &GALUN_META[tr->sample % GALUN_NUM_SAMPLES];
            float sr_ratio = (float)m->sr * (1.0f / 44100.0f);
            float sync_mult = (tr->sync < 2 && m->bpm > 10.0f) ? (bpm / m->bpm) : 1.0f;
            float pitch_mult = fm_exp2f(((float)tr->pitch_semi + (float)tr->pitch_cents * 0.01f + (float)P[P_BOCT] * 12.0f) * (1.0f / 12.0f));

            float lfo_inc = (0.05f + (float)tr->lfo_spd * 0.12f) / 44100.0f;
            tr->lfo_phase += lfo_inc;
            if (tr->lfo_phase >= 1.0f) { tr->lfo_phase -= 1.0f; tr->lfo_sh = rand_f() * 2.0f - 1.0f; }
            float lfo_v = 0.0f;
            if (tr->lfo_amt > 0) {
                if (lfo_wave == 0) lfo_v = fm_sinf(tr->lfo_phase * 6.283185f);
                else if (lfo_wave == 1) lfo_v = 1.0f - 4.0f * (tr->lfo_phase > 0.5f ? (tr->lfo_phase - 0.5f) : (0.5f - tr->lfo_phase));
                else if (lfo_wave == 2) lfo_v = tr->lfo_phase * 2.0f - 1.0f;
                else lfo_v = tr->lfo_sh;
                lfo_v *= (float)tr->lfo_amt * 0.01f;
            }

            /* Smooth continuous loop without forced jump */

            float sig_l = 0.0f, sig_r = 0.0f;
            float scan_norm = en_frozen ? 0.0f : ((float)tr->scan * 0.02f);

            if (tr->engine == 2) {
                /* ENGINE 2: LOOP (K1=Start, K2=Len, K3=Speed [75 -> 1.0x], K4=Wow/Age) */
                float start_s = (float)tr->k[0] * 0.01f * (float)m->num_samples;
                float len_s = (0.02f + (float)tr->k[1] * 0.0098f) * (float)m->num_samples;
                float end_s = start_s + len_s;
                if (end_s > (float)m->num_samples) end_s = (float)m->num_samples;
                if (end_s <= start_s + 16.0f) end_s = start_s + 16.0f;

                float spd = ((float)tr->k[2] / 50.0f) * (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : 1.0f));
                if (en_frozen || (!en_playing && active_key < 0)) spd = 0.0f;
                float wow = (float)tr->k[3] * 0.0002f * fm_sinf(tr->lfo_phase * 18.0f);
                tr->pos += sr_ratio * sync_mult * pitch_mult * (spd + wow + lfo_v * 0.3f);
                if (spd >= 0.0f) {
                    if (tr->pos >= end_s) tr->pos = start_s + (tr->pos - end_s);
                    if (tr->pos < start_s) tr->pos = start_s;
                } else {
                    if (tr->pos < start_s) tr->pos = end_s - 1.0f - (start_s - tr->pos);
                    if (tr->pos >= end_s) tr->pos = end_s - 1.0f;
                }

                float s = read_pcm_lerp(tr->sample, tr->pos);
                if (tr->k[3] > 5) {
                    float age = (float)tr->k[3] * 0.01f;
                    s = fm_tanhf(s * (1.0f + age * 2.5f));
                }
                sig_l = sig_r = s;
            }
            else if (tr->engine == 0) {
                /* ENGINE 0: GRAIN (K1=Pos, K2=Size, K3=Density, K4=Spray, SELECT=Scan) */
                float base_pos = (float)tr->k[0] * 0.01f * (float)m->num_samples;
                tr->pos += sr_ratio * scan_norm;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;

                float cur_center = base_pos + tr->pos + lfo_v * (float)m->num_samples * 0.25f;
                while (cur_center >= (float)m->num_samples) cur_center -= (float)m->num_samples;
                while (cur_center < 0.0f) cur_center += (float)m->num_samples;

                uint32_t g_len = (uint32_t)((10.0f + (float)tr->k[1] * 3.9f) * 44.1f);
                uint32_t dens_div = 2u + (uint32_t)((100 - tr->k[2]) * 0.12f);
                if (++grain_cnt >= (g_len / dens_div)) {
                    grain_cnt = 0;
                    for (int g = 0; g < MAX_GRAINS; g++) {
                        if (!grains[g].active) {
                            grains[g].active = 1; grains[g].trk = (uint8_t)t;
                            grains[g].phase = 0.0f; grains[g].inc = 1.0f / (float)g_len;
                            float spray = (rand_f() * 2.0f - 1.0f) * ((float)tr->k[3] * 0.01f) * (float)m->num_samples * 0.4f;
                            grains[g].pos = cur_center + spray;
                            grains[g].speed = sr_ratio * pitch_mult * (scan_norm < 0.0f ? -1.0f : 1.0f);
                            grains[g].pan = (rand_f() * 2.0f - 1.0f) * 0.6f;
                            break;
                        }
                    }
                }
                for (int g = 0; g < MAX_GRAINS; g++) {
                    if (grains[g].active && grains[g].trk == (uint8_t)t) {
                        float gs = read_pcm_lerp(tr->sample, grains[g].pos);
                        float w = fm_sinf(grains[g].phase * 3.1415926f);
                        gs *= w * w;
                        sig_l += gs * (0.5f - grains[g].pan * 0.5f);
                        sig_r += gs * (0.5f + grains[g].pan * 0.5f);
                        grains[g].pos += grains[g].speed;
                        grains[g].phase += grains[g].inc;
                        if (grains[g].phase >= 1.0f) grains[g].active = 0;
                    }
                }
            }
            else if (tr->engine == 1) {
                /* ENGINE 1: STRETCH (K1=Pos, K2=Time, K3=Smooth, K4=Shimmer Oct) */
                float time_rate = (float)tr->k[1] * 0.01f * scan_norm;
                tr->pos += sr_ratio * time_rate;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;

                float anchor = (float)tr->k[0] * 0.01f * (float)m->num_samples + tr->pos + lfo_v * 4000.0f;
                float win_len = 800.0f + (float)tr->k[2] * 32.0f;
                tr->phase += (sr_ratio * pitch_mult) / win_len;
                if (tr->phase >= 1.0f) tr->phase -= 1.0f;

                float p1 = anchor + tr->phase * win_len;
                float p2 = anchor + ((tr->phase + 0.5f >= 1.0f ? tr->phase - 0.5f : tr->phase + 0.5f)) * win_len;
                float w1 = fm_sinf(tr->phase * 3.1415926f);
                float w2 = fm_cosf(tr->phase * 3.1415926f);
                float main_s = read_pcm_lerp(tr->sample, p1) * (w1 * w1) + read_pcm_lerp(tr->sample, p2) * (w2 * w2);

                float shim = 0.0f;
                if (tr->k[3] < 48) {
                    float amt = (float)(50 - tr->k[3]) * 0.02f;
                    shim = read_pcm_lerp(tr->sample, anchor + tr->phase * win_len * 0.5f) * amt * 0.7f;
                } else if (tr->k[3] > 52) {
                    float amt = (float)(tr->k[3] - 50) * 0.02f;
                    shim = read_pcm_lerp(tr->sample, anchor + tr->phase * win_len * 2.0f) * amt * 0.6f;
                }
                sig_l = sig_r = main_s + shim;
            }
            else if (tr->engine == 3) {
                /* ENGINE 3: SLICE (K1=Slices, K2=Prob, K3=Decay, K4=Stutter) */
                int slices = 4 + (tr->k[0] * 12) / 100;
                uint32_t slice_len = m->num_samples / (uint32_t)slices;
                if (step_trig && tr->k[1] > 5) {
                    if ((int)(rand_f() * 100.0f) < tr->k[1]) {
                        uint32_t idx = xorshift() % (uint32_t)slices;
                        tr->pos = (float)(idx * slice_len);
                        tr->env_val = 1.0f;
                    }
                }
                uint32_t stutter_len = slice_len / (1u + (tr->k[3] >> 4));
                if (stutter_len < 128u) stutter_len = 128u;
                tr->pos += sr_ratio * sync_mult * pitch_mult * ((en_frozen || (!en_playing && active_key < 0)) ? 0.0f : 1.0f);
                uint32_t cur_slice_start = ((uint32_t)tr->pos / slice_len) * slice_len;
                if (tr->pos >= (float)(cur_slice_start + stutter_len)) tr->pos = (float)cur_slice_start;
                float dec = 0.9990f + (float)tr->k[2] * 0.0000099f;
                tr->env_val *= dec;
                sig_l = sig_r = read_pcm_lerp(tr->sample, tr->pos) * tr->env_val;
            }
            else if (tr->engine == 4) {
                float rate = 0.5f + (float)tr->k[0] * 0.08f, depth = (float)tr->k[1] * 0.025f, brake = (float)tr->k[2] * 0.01f;
                tr->lfo_phase += rate / 44100.0f; if (tr->lfo_phase >= 1.0f) tr->lfo_phase -= 1.0f;
                float dir = (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : ((float)tr->scan / 50.0f)));
                float vel = (dir * (1.0f - brake) + fm_sinf(tr->lfo_phase * 6.283185f) * depth) * pitch_mult;
                if (en_frozen || (!en_playing && active_key < 0)) vel = 0.0f;
                tr->pos += sr_ratio * vel;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                sig_l = sig_r = fm_tanhf(read_pcm_lerp(tr->sample, tr->pos) * (1.0f + (float)tr->k[3] * 0.025f));
            } else {
                float dir = (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : ((float)tr->scan / 50.0f)));
                if (en_frozen || (!en_playing && active_key < 0)) dir = 0.0f;
                tr->pos += sr_ratio * pitch_mult * dir;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                float dry_v = read_pcm_lerp(tr->sample, tr->pos);
                tr->phase += 1.0f; if (tr->phase >= 1400.0f) tr->phase -= 1400.0f;
                float env_a = fm_sinf((tr->phase / 1400.0f) * 3.1415926f);
                float fr = 0.75f + (float)tr->k[0] * 0.005f, det = 1.0f + (float)tr->k[2] * 0.0004f;
                float v_up = read_pcm_lerp(tr->sample, tr->pos + tr->phase * (1.498f * fr * det - 1.0f)) * env_a;
                float v_dn = read_pcm_lerp(tr->sample, tr->pos + tr->phase * (0.5f * fr - 1.0f)) * env_a;
                float hm = (float)tr->k[1] * 0.0085f, bd = 0.25f + (float)tr->k[3] * 0.007f;
                tr->reso_lp += bd * ((dry_v + v_up * hm) - tr->reso_lp);
                sig_l = tr->reso_lp + v_dn * hm * 0.5f; sig_r = dry_v * 0.8f + v_up * hm + v_dn * hm * 0.5f;
            }
            float v_gain = (float)tr->vol * 0.01f;
            float p_norm = (float)tr->pan * 0.02f;
            sum_l += sig_l * v_gain * (1.0f - (p_norm > 0.0f ? p_norm : 0.0f));
            sum_r += sig_r * v_gain * (1.0f + (p_norm < 0.0f ? p_norm : 0.0f));
        }
        if (FX_PAR[4][3] > 1) {
            static float wm_l = 0.0f, wm_r = 0.0f;
            float drv = 1.0f + (float)FX_PAR[4][0] * 0.09f, wrm = (float)FX_PAR[4][1] * 0.01f, pnc = 1.0f + (float)FX_PAR[4][2] * 0.015f, sm = (float)FX_PAR[4][3] * 0.01f;
            wm_l += 0.08f * (sum_l - wm_l); wm_r += 0.08f * (sum_r - wm_r);
            float sl = fm_tanhf((sum_l + wm_l * wrm * 1.4f) * drv) * pnc, sr = fm_tanhf((sum_r + wm_r * wrm * 1.4f) * drv) * pnc;
            sum_l = sum_l * (1.0f - sm) + sl * sm; sum_r = sum_r * (1.0f - sm) + sr * sm;
        }
        if (FX_PAR[5][3] > 1) {
            static uint32_t cc = 0; static float chl = 0.0f, chr = 0.0f, ctl = 0.0f, ctr = 0.0f;
            if (++cc >= 1u + ((uint32_t)FX_PAR[5][1] >> 2)) { cc = 0; float q = 2.0f + (float)(100 - FX_PAR[5][0]) * 0.45f; chl = (float)((int)(sum_l * q)) / q; chr = (float)((int)(sum_r * q)) / q; }
            float ta = 0.04f + (float)FX_PAR[5][2] * 0.009f; ctl += ta * (chl - ctl); ctr += ta * (chr - ctr);
            float cm = (float)FX_PAR[5][3] * 0.01f; sum_l = sum_l * (1.0f - cm) + ctl * cm; sum_r = sum_r * (1.0f - cm) + ctr * cm;
        }
        if (FX_PAR[6][3] > 1) {
            ring_phase += (30.0f + (float)FX_PAR[6][0] * 18.0f) / 44100.0f; if (ring_phase >= 1.0f) ring_phase -= 1.0f;
            float ml = fm_sinf(ring_phase * 6.283185f), mr = fm_sinf((ring_phase + (float)FX_PAR[6][2] * 0.005f) * 6.283185f);
            if (FX_PAR[6][1] > 50) { ml = ml >= 0.0f ? 1.0f : -1.0f; mr = mr >= 0.0f ? 1.0f : -1.0f; }
            float rm = (float)FX_PAR[6][3] * 0.01f; sum_l = sum_l * (1.0f - rm) + (sum_l * ml) * rm; sum_r = sum_r * (1.0f - rm) + (sum_r * mr) * rm;
        }
        if (FX_PAR[0][3] > 1) {
            static float bp_l = 0.0f, bp_r = 0.0f;
            float fm = (float)FX_PAR[0][3] * 0.01f, fq = (float)FX_PAR[0][0] * 0.01f, f = 0.03f + fq * fq * 0.75f, q = 1.0f - (float)FX_PAR[0][1] * 0.0088f;
            float hp_v_l = sum_l - lp_l - q * bp_l; bp_l += f * hp_v_l; lp_l += f * bp_l;
            float hp_v_r = sum_r - lp_r - q * bp_r; bp_r += f * hp_v_r; lp_r += f * bp_r;
            float fl = (FX_PAR[0][2] > 50) ? hp_v_l : lp_l, fr = (FX_PAR[0][2] > 50) ? hp_v_r : lp_r;
            sum_l = sum_l * (1.0f - fm) + fl * fm; sum_r = sum_r * (1.0f - fm) + fr * fm;
        }
        cho_l[cho_wr] = sum_l; cho_r[cho_wr] = sum_r;
        if (FX_PAR[3][3] > 1) {
            cho_lfo += (0.15f + (float)FX_PAR[3][0] * 0.05f) / 44100.0f; if (cho_lfo >= 1.0f) cho_lfo -= 1.0f;
            float dp = 80.0f + (float)FX_PAR[3][1] * 5.0f, wide = (float)FX_PAR[3][2] * 0.01f;
            float s1_v = fm_sinf(cho_lfo * 6.283185f), s2_v = s1_v * (1.0f - 2.0f * wide);
            uint32_t t1 = 160u + (uint32_t)((0.5f + 0.5f * s1_v) * dp), t2 = 160u + (uint32_t)((0.5f + 0.5f * s2_v) * dp);
            float cm = (float)FX_PAR[3][3] * 0.0075f; sum_l += cho_r[(cho_wr - t1) & CHO_MASK] * cm; sum_r += cho_l[(cho_wr - t2) & CHO_MASK] * cm;
        }
        if (FX_PAR[7][3] > 1) {
            fx_lfo_phase += (0.1f + (float)FX_PAR[7][0] * 0.06f) / 44100.0f; if (fx_lfo_phase >= 1.0f) fx_lfo_phase -= 1.0f;
            uint32_t ft = 18u + (uint32_t)((0.5f + 0.5f * fm_sinf(fx_lfo_phase * 6.283185f)) * (25.0f + (float)FX_PAR[7][1] * 1.8f));
            float fl_fb = (float)FX_PAR[7][2] * 0.0085f, flm = (float)FX_PAR[7][3] * 0.0075f;
            float fl_l = cho_l[(cho_wr - ft) & CHO_MASK], fl_r = cho_r[(cho_wr - ft) & CHO_MASK];
            cho_l[cho_wr] = fm_tanhf(sum_l + fl_l * fl_fb); cho_r[cho_wr] = fm_tanhf(sum_r + fl_r * fl_fb);
            sum_l += fl_l * flm; sum_r += fl_r * flm;
        }
        cho_wr = (cho_wr + 1u) & CHO_MASK;
        if (FX_PAR[1][3] > 1 || FX_PAR[2][3] > 1) {
            static float dl_lp_l = 0.0f, dl_lp_r = 0.0f, rv_lp_l = 0.0f, rv_lp_r = 0.0f;
            uint32_t tap = 600u + (uint32_t)FX_PAR[1][0] * 240u;
            uint32_t t1 = (dly_wr - tap) & DLY_MASK, t2 = (dly_wr - ((tap * 3u) >> 1)) & DLY_MASK;
            float d_fb = 0.12f + (float)FX_PAR[1][1] * 0.0075f, d_tn = 0.05f + (float)FX_PAR[1][2] * 0.009f;
            dl_lp_l += d_tn * (dly_r[t1] - dl_lp_l); dl_lp_r += d_tn * (dly_l[t2] - dl_lp_r);
            float r_sz = 0.35f + (float)FX_PAR[2][0] * 0.015f, r_fb = 0.25f + (float)FX_PAR[2][1] * 0.0068f, r_dmp = 0.06f + (float)(100 - FX_PAR[2][2]) * 0.009f;
            uint32_t rt1 = (dly_wr - (uint32_t)(1733.0f * r_sz)) & DLY_MASK, rt2 = (dly_wr - (uint32_t)(2879.0f * r_sz)) & DLY_MASK;
            rv_lp_l += r_dmp * (dly_l[rt1] - rv_lp_l); rv_lp_r += r_dmp * (dly_r[rt2] - rv_lp_r);
            dly_l[dly_wr] = fm_tanhf(sum_l + dl_lp_l * d_fb + rv_lp_r * r_fb * 0.5f);
            dly_r[dly_wr] = fm_tanhf(sum_r + dl_lp_r * d_fb + rv_lp_l * r_fb * 0.5f);
            sum_l += dl_lp_l * ((float)FX_PAR[1][3] * 0.0075f) + rv_lp_l * ((float)FX_PAR[2][3] * 0.0075f);
            sum_r += dl_lp_r * ((float)FX_PAR[1][3] * 0.0075f) + rv_lp_r * ((float)FX_PAR[2][3] * 0.0075f);
        }
        dly_wr = (dly_wr + 1u) & DLY_MASK;
        if (sum_l > 0.99f) sum_l = 0.99f; if (sum_l < -0.99f) sum_l = -0.99f;
        if (sum_r > 0.99f) sum_r = 0.99f; if (sum_r < -0.99f) sum_r = -0.99f;
        out_lr[i * 2u] = (int32_t)(sum_l * master_g);
        out_lr[i * 2u + 1u] = (int32_t)(sum_r * master_g);
        en_pad_level = sum_l < 0.0f ? -sum_l : sum_l;
    }
    en_bars++;
}
