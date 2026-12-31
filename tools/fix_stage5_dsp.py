with open("app/dsp/amb.c") as f: c = f.read()

# 1. Force clean initial LOOP values: STRT=0, LEN=100, SPD=50, WOW=0
c = c.replace('{"GalunInit", {0, 100, 22, 0,', '{"GalunInit", {0, 100, 50, 0,')
c = c.replace('{"GalunInit", {0, 100, 38, 0,', '{"GalunInit", {0, 100, 50, 0,')
c = c.replace('{"GalunInit", {0, 100, 75, 0,', '{"GalunInit", {0, 100, 50, 0,')
c = c.replace('{0,100,22,0}', '{0,100,50,0}')

# 2. Fix LOOP bidirectional wrap (so reverse playback loops infinitely!) & keyboard trigger in reverse
old_loop_wrap = "                if (tr->pos >= end_s || tr->pos < start_s) tr->pos = start_s;"
new_loop_wrap = """                if (spd >= 0.0f) {
                    if (tr->pos >= end_s) tr->pos = start_s + (tr->pos - end_s);
                    if (tr->pos < start_s) tr->pos = start_s;
                } else {
                    if (tr->pos < start_s) tr->pos = end_s - 1.0f - (start_s - tr->pos);
                    if (tr->pos >= end_s) tr->pos = end_s - 1.0f;
                }"""
assert old_loop_wrap in c, "old_loop_wrap not found"
c = c.replace(old_loop_wrap, new_loop_wrap)

old_key_loop = "if (T[trk].engine == 2) T[trk].pos = (float)(T[trk].k[0] * 0.01f * ns);"
new_key_loop = """if (T[trk].engine == 2) {
                float st = (float)T[trk].k[0] * 0.01f * (float)ns;
                float ln = (float)(T[trk].k[1] < 2 ? 2 : T[trk].k[1]) * 0.01f * (float)ns;
                T[trk].pos = (T[trk].scan < 0) ? (st + ln - 1.0f) : st;
            }"""
assert old_key_loop in c, "old_key_loop not found"
c = c.replace(old_key_loop, new_key_loop)

# 3. Fix GRAIN & STRETCH exact 0..100 POS mapping (0 = far left, 100 = far right) without drift!
c = c.replace("T[t].scan = 50;", "T[t].scan = 0;")
c = c.replace("T[1].scan = 50;", "T[1].scan = 0;")
c = c.replace("T[2].scan = 50;", "T[2].scan = 0;")

old_pn = """float galun_trk_pos_norm(int t) {
    t &= 3;
    uint32_t ns = GALUN_META[T[t].sample % GALUN_NUM_SAMPLES].num_samples;
    if (!ns) return 0.0f;
    float p = T[t].pos;
    if (T[t].engine == 0 || T[t].engine == 1) {
        p += (float)T[t].k[0] * 0.01f * (float)ns;
        while (p >= (float)ns) p -= (float)ns;
        while (p < 0.0f) p += (float)ns;
    }
    return p / (float)ns;
}"""
new_pn = """float galun_trk_pos_norm(int t) {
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
}"""
assert old_pn in c, "old_pn not found"
c = c.replace(old_pn, new_pn)

# Reset tr->pos = 0 when K1 (POS) is turned in GRAIN/STRETCH so 0 is exact start and 100 is exact end!
c = c.replace("if (param >= P_PAD && param <= P_PULSE) { T[trk].k[param - P_PAD] = (uint8_t)value; T[trk].k_eng[T[trk].engine][param - P_PAD] = (uint8_t)value; }",
              "if (param >= P_PAD && param <= P_PULSE) { T[trk].k[param - P_PAD] = (uint8_t)value; T[trk].k_eng[T[trk].engine][param - P_PAD] = (uint8_t)value; if (param == P_PAD && (T[trk].engine == 0 || T[trk].engine == 1)) T[trk].pos = 0.0f; }")

# 4. Add explicit ON/OFF toggle per FX slot (with remembered Mix level!)
old_fx_api = "int galun_fx_is_active(int slot) { return FX_PAR[slot & 7][3] > 2; }"
new_fx_api = """static uint8_t FX_ON[8] = {0, 0, 0, 0, 0, 0, 0, 0};
static uint8_t FX_MEM_MIX[8] = {65, 50, 50, 55, 60, 50, 50, 55};
int galun_fx_is_active(int slot) { return FX_ON[slot & 7]; }
void galun_fx_toggle(int slot) {
    slot &= 7;
    if (FX_ON[slot]) { FX_ON[slot] = 0; if (FX_PAR[slot][3] > 2) FX_MEM_MIX[slot] = FX_PAR[slot][3]; FX_PAR[slot][3] = 0; }
    else { FX_ON[slot] = 1; if (FX_PAR[slot][3] <= 2) FX_PAR[slot][3] = FX_MEM_MIX[slot]; }
}"""
assert old_fx_api in c, "old_fx_api not found"
c = c.replace(old_fx_api, new_fx_api)
c = c.replace("FX_PAR[slot & 7][k & 3] = (uint8_t)v;",
              "FX_PAR[slot & 7][k & 3] = (uint8_t)v; if ((k & 3) == 3) { FX_ON[slot & 7] = (v > 2) ? 1 : 0; if (v > 2) FX_MEM_MIX[slot & 7] = (uint8_t)v; }")

# Keep LOOP default scan = 50 forward while GRAIN/STRETCH scan = 0 stationary
c = c.replace("T[t].scan = 0;", "T[t].scan = (T[t].engine == 2) ? 50 : 0;")

open("app/dsp/amb.c", "w").write(c)
print("STAGE 5 DSP READY!")
