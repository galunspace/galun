/* GALUN v0.3 - Dual-Deck Vocal Granular Stretch Tape Looper + Stereo Chorus + Dual LFO */
#include "amb.h"
#include "fastmath.h"
#include "galun_samples.h"

const char *const EN_NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
const char *const EN_MODE_NAME[EN_NMODES] = {"Chromatic", "Dorian", "Phrygian", "Lydian", "Mixolyd.", "Aeolian", "Pent maj", "Pent min"};
const uint16_t EN_MODE_POOL[EN_NMODES] = {0x0FFF, 0x0AD5, 0x05AB, 0x0D55, 0x06D5, 0x05AD, 0x0295, 0x04A9};
const uint8_t EN_LOOP_LEN[EN_NLOOP] = {13, 17, 23, 29};
const uint8_t EN_DRUM_N[EN_NDRUM] = {16, 12, 7};

static const en_param_t PARAMS[P_NPARAMS] = {
    {"Deck A", 0, 100, 80},     {"Deck B", 0, 100, 80},     {"Stretch", 0, 100, 50},    {"GrainMix", 0, 100, 45},
    {"Sample A", 0, GALUN_NUM_SAMPLES - 1, 2}, {"Speed A", -100, 100, 50}, {"LFO1 Spd", 0, 100, 25}, {"LFO1 Amt", 0, 100, 35},
    {"Dirt", 0, 100, 15},       {"EchoTime", 0, 5, 2},      {"Reverb", 0, 100, 45},     {"Filter", 10, 100, 95},
    {"Sample B", 0, GALUN_NUM_SAMPLES - 1, 0}, {"Speed B", -100, 100, 50}, {"GrainSz", 5, 100, 45}, {"Scatter", 0, 100, 30},
    {"Tune", -50, 50, 0},       {"MIDI out", 0, 1, 1},      {"Tempo", 30, 120, 106},    {"Root", 0, 11, 0},
    {"Mode", 0, EN_NMODES - 1, 0}, {"Octave", -2, 2, 0},    {"Stereo", 0, 100, 65},     {"PitchB", -12, 12, 0},
    {"LFO2 Spd", 0, 100, 30},   {"Echo", 0, 100, 30},       {"WowFlut", 0, 100, 20},    {"LFO2 Amt", 0, 100, 25},
};
const en_param_t *en_param_info(int i) { return (i >= 0 && i < P_NPARAMS) ? &PARAMS[i] : &PARAMS[0]; }

static const struct {
    const char *name;
    int8_t v[P_NPARAMS];
} PIECES[EN_NPIECES] = {
    {"GalunMix",  {85, 80, 50, 40, 2, 50, 25, 35, 15, 2, 45, 95, 0, 50, 45, 30, 0, 1, 108, 0, 0, 0, 65, 0, 30, 30, 20, 20}},
    {"AngelCld",  {30, 95, 15, 85, 3, 40, 15, 70, 10, 3, 75, 85, 0, 45, 75, 65, 0, 1, 106, 0, 0, 0, 90, 0, 10, 50, 35, 15}},
    {"OperaDrf",  {40, 90, 25, 70, 1, 50, 20, 60, 20, 4, 80, 80, 6, 40, 65, 50, 0, 1, 117, 0, 0, 0, 85, 0, 25, 45, 30, 25}},
    {"MeatNoiz",  {95, 65, 65, 55, 3, 55, 60, 45, 75, 1, 35, 90, 1, 60, 20, 80, 0, 1, 70,  0, 0, 0, 40, -5, 75, 40, 45, 70}},
    {"VoxMello",  {0,  95, 35, 60, 2, 50, 12, 40, 10, 2, 60, 90, 5, 50, 55, 20, 0, 1, 80,  9, 0, 0, 80, 0, 5,  35, 25, 10}},
    {"ElekGltc",  {80, 85, 60, 75, 2, 50, 45, 50, 45, 1, 40, 95, 1, 50, 15, 85, 0, 1, 106, 0, 0, 0, 70, 7, 80, 45, 15, 65}},
    {"MilkTape",  {75, 85, 45, 35, 2, 45, 30, 45, 30, 2, 55, 85, 4, 48, 50, 35, 0, 1, 150, 0, 0, 0, 60, 0, 35, 30, 50, 30}},
    {"RevVoid",   {60, 90, 20, 90, 3, -45, 18, 80, 50, 4, 85, 70, 6, -40, 80, 75, 0, 1, 60, 0, 0, -1, 95, 0, 40, 65, 60, 50}},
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
    *b = 0;
    return b;
}

void en_param_text(int i, int v, char *buf) {
    if ((i == P_DENSITY || i == P_BRIGHT) && v >= 0 && v < GALUN_NUM_SAMPLES) {
        const char *nm = GALUN_META[v].name;
        int k = 0;
        while (nm[k] && k < 9) { buf[k] = nm[k]; k++; }
        buf[k] = 0;
        return;
    }
    itoa_s(v, buf);
}

static const int8_t ADPCM_IDX[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
static const int16_t ADPCM_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

typedef struct {
    int samp_idx;
    uint32_t cur_sample;
    int32_t pred;
    int step_idx;
    float last_val;
    float prev_val;
} adpcm_stream_t;

static inline float adpcm_next(adpcm_stream_t *st, int s_idx) {
    if (s_idx < 0 || s_idx >= GALUN_NUM_SAMPLES) return 0.0f;
    const galun_sample_meta_t *m = &GALUN_META[s_idx];
    if (st->samp_idx != s_idx || st->cur_sample >= m->num_samples) {
        st->samp_idx = s_idx;
        st->cur_sample = 0;
        st->pred = 0;
        st->step_idx = 0;
    }
    uint32_t byte_pos = m->offset + (st->cur_sample >> 1);
    uint8_t b = GALUN_BLOB[byte_pos];
    uint8_t nib = (st->cur_sample & 1u) ? (b >> 4) : (b & 0x0Fu);
    int step = ADPCM_STEP[st->step_idx];
    int diff = step >> 3;
    if (nib & 4) diff += step;
    if (nib & 2) diff += step >> 1;
    if (nib & 1) diff += step >> 2;
    if (nib & 8) st->pred -= diff; else st->pred += diff;
    if (st->pred > 32767) st->pred = 32767;
    if (st->pred < -32768) st->pred = -32768;
    st->step_idx += ADPCM_IDX[nib];
    if (st->step_idx < 0) st->step_idx = 0;
    if (st->step_idx > 88) st->step_idx = 88;
    st->cur_sample++;
    st->prev_val = st->last_val;
    st->last_val = (float)st->pred * (1.0f / 32768.0f);
    return st->last_val;
}

#define RING_LEN 16384u
#define RING_MASK (RING_LEN - 1u)
#define MAX_GRAINS 6

typedef struct {
    float pos;
    float speed;
    float phase;
    float inc;
    float pan;
    int active;
} grain_t;

static float ring_a[RING_LEN];
static float ring_b[RING_LEN];
static uint32_t wr_a = 0, wr_b = 0;
static adpcm_stream_t dec_a, dec_b;
static float phase_a = 0.0f, phase_b = 0.0f;
static grain_t grains[MAX_GRAINS];
static uint32_t grain_spawn_cnt = 0;
static uint32_t rng_state = 0x12345678u;

#define CHORUS_LEN 1024u
#define CHORUS_MASK (CHORUS_LEN - 1u)
static float cho_l[CHORUS_LEN], cho_r[CHORUS_LEN];
static uint32_t cho_wr = 0;
static float cho_lfo = 0.0f;

/* Dual LFO state (LFO1: smooth sine drift, LFO2: Sample & Hold glitch/pitch) */
static float lfo1_phase = 0.0f;
static float lfo2_phase = 0.0f;
static float lfo2_sh_val = 0.0f;

#define DELAY_LEN 8192u
#define DELAY_MASK (DELAY_LEN - 1u)
static float dly_l[DELAY_LEN], dly_r[DELAY_LEN];
static uint32_t dly_wr = 0;
static float lp_l = 0.0f, lp_r = 0.0f, wow_phase = 0.0f;
static int16_t P[P_NPARAMS];
static uint32_t active_pool = 0x0FFF;
static int key_note_offset = 0;

volatile uint8_t en_playing = 1, en_frozen = 0, en_ext = 0;
volatile uint8_t en_chord[EN_NPAD] = {60, 64, 67, 71};
volatile uint8_t en_chord_root = 0;
volatile uint8_t en_chord_n = 4;
volatile float en_drift = 0.0f, en_pad_level = 0.0f, en_bass_level = 0.0f;
volatile uint8_t en_loop_pos[EN_NLOOP] = {0};
volatile int8_t en_loop_note[EN_NLOOP][EN_LOOP_MAX];
volatile float en_loop_glow[EN_NLOOP] = {0};
volatile uint8_t en_drum_pos[EN_NDRUM] = {0};
volatile uint32_t en_drum_pat[EN_NDRUM] = {0x5555, 0x1111, 0x24};
volatile float en_drum_glow[EN_NDRUM] = {0};
volatile uint32_t en_bars = 0;
volatile float en_arc = 0.0f;
volatile uint8_t en_pulse_rest = 0;
volatile uint8_t en_pad_note[EN_NPAD] = {60, 64, 67, 71};
volatile float en_pad_amp[EN_NPAD] = {0.5f, 0.5f, 0.5f, 0.5f};

static inline uint32_t xorshift32(void) {
    uint32_t x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return rng_state = x;
}
static inline float rand_f(void) { return (float)(xorshift32() & 0xFFFFu) * (1.0f / 65536.0f); }

void en_init(void) {
    for (int i = 0; i < P_NPARAMS; i++) P[i] = PARAMS[i].def;
    dec_a.samp_idx = -1; dec_b.samp_idx = -1;
    for (uint32_t i = 0; i < RING_LEN; i++) { ring_a[i] = 0.0f; ring_b[i] = 0.0f; }
    for (uint32_t i = 0; i < CHORUS_LEN; i++) { cho_l[i] = 0.0f; cho_r[i] = 0.0f; }
    for (uint32_t i = 0; i < DELAY_LEN; i++) { dly_l[i] = 0.0f; dly_r[i] = 0.0f; }
    for (int g = 0; g < MAX_GRAINS; g++) grains[g].active = 0;
    en_playing = 1; en_frozen = 0;
}

void en_set(int param, int value) {
    if (param >= 0 && param < P_NPARAMS) P[param] = (int16_t)value;
}

void en_pool(uint32_t pool) {
    active_pool = pool;
    int found = -1;
    for (int k = 11; k >= 1; k--) {
        if (pool & (1u << k)) { found = k; break; }
    }
    key_note_offset = (found > 0) ? found : 0;
    en_chord_root = (uint8_t)key_note_offset;
    en_chord[0] = (uint8_t)(60 + key_note_offset);
}

void en_play(int on) { en_playing = (uint8_t)(on ? 1 : 0); }
void en_next(void) { P[P_BRIGHT] = (int16_t)((P[P_BRIGHT] + 1) % GALUN_NUM_SAMPLES); }
void en_freeze(int on) { en_frozen = (uint8_t)(on ? 1 : 0); }
void en_seed(uint32_t s) { if (s) rng_state ^= s; }
void en_panic(void) { en_playing = 0; }
void en_regrow(void) { dec_a.samp_idx = -1; dec_b.samp_idx = -1; }
void en_clock(int msg) {
    if (msg == EN_CLK_START) en_playing = 1;
    else if (msg == EN_CLK_STOP) en_playing = 0;
}

uint32_t en_euclid(int k, int n, int rot) { (void)k; (void)n; (void)rot; return 0x5555u; }
int en_scale(uint32_t pool, int *steps) {
    int c = 0;
    for (int i = 0; i < 12; i++) if (pool & (1u << i)) steps[c++] = i;
    return c;
}
int en_chord_tones(uint32_t pool, int root, int deg, int *pcs) {
    (void)pool; (void)deg;
    pcs[0] = root % 12; pcs[1] = (root + 4) % 12; pcs[2] = (root + 7) % 12;
    return 3;
}
void en_voice_lead(const int *from, const int *pcs, int ntones, int *to, int lo, int hi) {
    (void)from; (void)lo; (void)hi;
    for (int i = 0; i < EN_NPAD; i++) to[i] = 60 + pcs[i % ntones];
}
const char *en_chord_name(const int *pcs, int n, char *buf) {
    (void)n;
    const char *nm = EN_NOTE_NAME[pcs[0] % 12];
    int i = 0; while (nm[i]) { buf[i] = nm[i]; i++; }
    buf[i] = 0;
    return buf;
}

static inline float pitch_ratio(int semitones) {
    return fm_exp2f((float)semitones * (1.0f / 12.0f));
}

void en_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12) {
    float vol_a = (float)P[P_PAD] * 0.01f;
    float vol_b = (float)P[P_BELLS] * 0.01f;
    float stretch = (float)P[P_BASS] * 0.01f;
    float grain_mix = (float)P[P_PULSE] * 0.01f;
    int samp_a = P[P_DENSITY];
    int samp_b = P[P_BRIGHT];
    float spd_a = (float)P[P_EVOLVE] * 0.02f;
    float spd_b = (float)P[P_SWELL] * 0.02f;
    float grain_sz_ms = 15.0f + (float)P[P_BTONE] * 3.2f;
    float scatter = (float)P[P_MOTION] * 0.01f;
    float dirt = (float)P[P_ECHO] * 0.01f;
    float rev_amt = (float)P[P_REVERB] * 0.01f;
    float echo_amt = (float)P[P_FIFTH] * 0.01f;
    float base_lp = 0.04f + (float)P[P_SIZE] * 0.009f;
    float wow_amt = (float)P[P_SWING] * 0.00015f;
    float stereo_w = (float)P[P_PADTONE] * 0.01f;

    /* LFO 1 & LFO 2 parameters */
    float lfo1_inc = (0.05f + (float)P[P_DRIFT] * 0.08f) / 44100.0f;
    float lfo1_amt = (float)P[P_HITS] * 0.01f;
    float lfo2_inc = (0.2f + (float)P[P_GLIDE] * 0.25f) / 44100.0f;
    float lfo2_amt = (float)P[P_HATS] * 0.01f;

    int total_semi = key_note_offset + P[P_BOCT] * 12;
    float key_pitch = pitch_ratio(total_semi) * (1.0f + (float)P[P_TUNE] * 0.001f);
    float deck_b_pitch = key_pitch * pitch_ratio(P[P_BASSOCT]);

    float step_a = 0.5f * (spd_a >= 0.0f ? spd_a : -spd_a) * key_pitch;
    float step_b = 0.5f * (spd_b >= 0.0f ? spd_b : -spd_b) * deck_b_pitch;
    if (en_frozen) { step_a = 0.0f; step_b = 0.0f; }

    float master_g = (float)gain_q12 * (1.0f / 4096.0f) * 8388607.0f;

    for (uint32_t i = 0; i < n; i++) {
        /* Advance LFO 1 (Smooth Sine) */
        lfo1_phase += lfo1_inc;
        if (lfo1_phase >= 1.0f) lfo1_phase -= 1.0f;
        float lfo1 = fm_sinf(lfo1_phase * 6.283185f); /* -1 .. +1 */

        /* Advance LFO 2 (Sample & Hold stepped random) */
        lfo2_phase += lfo2_inc;
        if (lfo2_phase >= 1.0f) {
            lfo2_phase -= 1.0f;
            lfo2_sh_val = rand_f() * 2.0f - 1.0f; /* -1 .. +1 */
        }

        wow_phase += 0.00008f;
        if (wow_phase > 1.0f) wow_phase -= 1.0f;
        float wow = 1.0f + fm_sinf(wow_phase * 6.283185f) * wow_amt;

        cho_lfo += 0.000022f;
        if (cho_lfo > 1.0f) cho_lfo -= 1.0f;

        float sig_a = 0.0f, sig_b = 0.0f;

        if (en_playing) {
            /* LFO 2 modulates tape pitch & glitch speed */
            float pitch_mod = 1.0f + lfo2_sh_val * lfo2_amt * 0.45f;

            phase_a += step_a * wow * (0.2f + stretch * 1.6f);
            while (phase_a >= 1.0f) {
                phase_a -= 1.0f;
                ring_a[wr_a & RING_MASK] = adpcm_next(&dec_a, samp_a);
                wr_a++;
            }
            float s0a = ring_a[(wr_a - 2u) & RING_MASK];
            float s1a = ring_a[(wr_a - 1u) & RING_MASK];
            sig_a = s0a + (s1a - s0a) * phase_a;

            phase_b += step_b * wow * pitch_mod * (0.2f + stretch * 1.6f);
            while (phase_b >= 1.0f) {
                phase_b -= 1.0f;
                ring_b[wr_b & RING_MASK] = adpcm_next(&dec_b, samp_b);
                wr_b++;
            }
            float s0b = ring_b[(wr_b - 2u) & RING_MASK];
            float s1b = ring_b[(wr_b - 1u) & RING_MASK];
            float dry_b = s0b + (s1b - s0b) * phase_b;

            /* LFO 1 modulates grain scan position & LFO 2 modulates grain size */
            float mod_grain_ms = grain_sz_ms * (1.0f + lfo2_sh_val * lfo2_amt * 0.5f);
            uint32_t grain_len_samples = (uint32_t)(mod_grain_ms * 44.1f);
            if (grain_len_samples < 256u) grain_len_samples = 256u;
            if (grain_len_samples > 12000u) grain_len_samples = 12000u;
            uint32_t spawn_period = grain_len_samples >> 2;

            if (++grain_spawn_cnt >= spawn_period) {
                grain_spawn_cnt = 0;
                for (int g = 0; g < MAX_GRAINS; g++) {
                    if (!grains[g].active) {
                        grains[g].active = 1;
                        grains[g].phase = 0.0f;
                        grains[g].inc = 1.0f / (float)grain_len_samples;
                        float scan_sweep = (lfo1 * 0.5f + 0.5f) * lfo1_amt * 8000.0f;
                        float jitter = rand_f() * scatter * 10000.0f + scan_sweep;
                        grains[g].pos = (float)((wr_b - 64u) & RING_MASK) - jitter;
                        if (grains[g].pos < 0.0f) grains[g].pos += (float)RING_LEN;
                        float oct = (rand_f() < scatter * 0.35f) ? (rand_f() > 0.5f ? 2.0f : 0.5f) : 1.0f;
                        grains[g].speed = deck_b_pitch * pitch_mod * oct * (spd_b < 0.0f ? -1.0f : 1.0f);
                        grains[g].pan = (rand_f() * 2.0f - 1.0f) * stereo_w;
                        break;
                    }
                }
            }

            float gr_l = 0.0f, gr_r = 0.0f;
            for (int g = 0; g < MAX_GRAINS; g++) {
                if (grains[g].active) {
                    uint32_t idx = ((uint32_t)grains[g].pos) & RING_MASK;
                    float gs = (g & 1) ? ring_b[idx] : (0.7f * ring_b[idx] + 0.3f * ring_a[idx]);
                    float w = fm_sinf(grains[g].phase * 3.1415926f);
                    gs *= w * w;
                    gr_l += gs * (0.5f - grains[g].pan * 0.5f);
                    gr_r += gs * (0.5f + grains[g].pan * 0.5f);
                    grains[g].pos += grains[g].speed;
                    if (grains[g].pos < 0.0f) grains[g].pos += (float)RING_LEN;
                    if (grains[g].pos >= (float)RING_LEN) grains[g].pos -= (float)RING_LEN;
                    grains[g].phase += grains[g].inc;
                    if (grains[g].phase >= 1.0f) grains[g].active = 0;
                }
            }

            float pan_spread = stereo_w * 0.22f;
            float mix_l = sig_a * vol_a * (1.0f + pan_spread) + (dry_b * (1.0f - grain_mix) * (1.0f - pan_spread) + gr_l * grain_mix * 1.4f) * vol_b;
            float mix_r = sig_a * vol_a * (1.0f - pan_spread) + (dry_b * (1.0f - grain_mix) * (1.0f + pan_spread) + gr_r * grain_mix * 1.4f) * vol_b;

            /* Stereo Dimension Chorus */
            cho_l[cho_wr] = mix_l;
            cho_r[cho_wr] = mix_r;
            if (stereo_w > 0.01f) {
                float mod = fm_sinf(cho_lfo * 6.283185f);
                uint32_t d_l = (uint32_t)(240.0f + mod * 110.0f);
                uint32_t d_r = (uint32_t)(240.0f - mod * 110.0f);
                float c_sig_l = cho_l[(cho_wr - d_l) & CHORUS_MASK];
                float c_sig_r = cho_r[(cho_wr - d_r) & CHORUS_MASK];
                float cw = stereo_w * 0.45f;
                mix_l = mix_l * (1.0f - cw * 0.3f) + c_sig_r * cw;
                mix_r = mix_r * (1.0f - cw * 0.3f) + c_sig_l * cw;
            }
            cho_wr = (cho_wr + 1u) & CHORUS_MASK;

            /* Tape Saturation & Grit */
            if (dirt > 0.01f) {
                float drv = 1.0f + dirt * 7.0f;
                mix_l = fm_tanhf(mix_l * drv) * (0.7f + 0.3f * dirt);
                mix_r = fm_tanhf(mix_r * drv) * (0.7f + 0.3f * dirt);
            }

            /* Low-pass Filter modulated gently by LFO 1 */
            float lp_cut = base_lp * (1.0f + lfo1 * lfo1_amt * 0.4f);
            if (lp_cut < 0.02f) lp_cut = 0.02f;
            if (lp_cut > 0.98f) lp_cut = 0.98f;
            lp_l += lp_cut * (mix_l - lp_l);
            lp_r += lp_cut * (mix_r - lp_r);

            /* Ping-Pong Tape Delay + Space Reverb */
            uint32_t tap1 = (dly_wr - 5512u) & DELAY_MASK;
            uint32_t tap2 = (dly_wr - 7919u) & DELAY_MASK;
            float d_in_l = lp_l + dly_r[tap1] * (0.35f + rev_amt * 0.45f);
            float d_in_r = lp_r + dly_l[tap2] * (0.35f + rev_amt * 0.45f);
            dly_l[dly_wr] = d_in_l;
            dly_r[dly_wr] = d_in_r;
            dly_wr = (dly_wr + 1u) & DELAY_MASK;

            float wet = echo_amt * 0.4f + rev_amt * 0.5f;
            float out_f_l = lp_l + dly_r[tap1] * wet;
            float out_f_r = lp_r + dly_l[tap2] * wet;

            if (out_f_l > 0.98f) out_f_l = 0.98f;
            if (out_f_l < -0.98f) out_f_l = -0.98f;
            if (out_f_r > 0.98f) out_f_r = 0.98f;
            if (out_f_r < -0.98f) out_f_r = -0.98f;

            out_lr[i * 2u] = (int32_t)(out_f_l * master_g);
            out_lr[i * 2u + 1u] = (int32_t)(out_f_r * master_g);

            en_pad_level = sig_a < 0.0f ? -sig_a : sig_a;
            en_bass_level = dry_b < 0.0f ? -dry_b : dry_b;
        } else {
            out_lr[i * 2u] = 0;
            out_lr[i * 2u + 1u] = 0;
        }
    }
    en_bars++;
}
