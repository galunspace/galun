with open("app/dsp/amb.c") as f: c = f.read()

# 1. Exact 5 engines: GRAIN, STRETCH, LOOP, SLICE, VOCODER
c = c.replace('const char *const GALUN_ENG_NAME[7] = {"GRAIN", "STRETCH", "LOOP", "SLICE", "DUB", "CHOP", "VOCODER"};',
              'const char *const GALUN_ENG_NAME[5] = {"GRAIN", "STRETCH", "LOOP", "SLICE", "VOCODER"};')
c = c.replace('% 7', '% 5').replace('+ 6)) % 5', '+ 4)) % 5')
c = c.replace('uint8_t k_eng[7][4];', 'uint8_t k_eng[5][4];')
c = c.replace('uint8_t dk[7][4]={{35,45,65,30},{20,30,65,50},{0,100,50,0},{50,50,75,0},{45,65,55,50},{5,60,0,75},{40,65,50,35}};for(int e=0;e<7;e++)',
              'uint8_t dk[5][4]={{35,45,65,30},{20,30,65,50},{0,100,50,0},{50,50,75,0},{40,65,50,35}};for(int e=0;e<5;e++)')

# 2. Replace DUB(4)/CHOP(5)/VOCODER(6) with clean VOCODER as engine 4
s0 = c.index("            else if (tr->engine == 4) {")
s1 = c.index("            float v_gain = (float)tr->vol * 0.01f;")
vocoder_code = """            else {
                /* ENGINE 4: VOCODER (Formant + Resonator: K1=Formant, K2=Reso, K3=Talk, K4=Chord) */
                float dir = (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : ((float)tr->scan / 50.0f)));
                if (en_frozen || (!en_playing && active_key < 0)) dir = 0.0f;
                tr->pos += sr_ratio * dir;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                float exc = read_pcm_lerp(tr->sample, tr->pos);

                float form_shift = 0.5f + (float)tr->k[0] * 0.015f + ((float)tr->k[2] * 0.004f) * fm_sinf(tr->lfo_phase * 6.283185f);
                uint8_t d1 = (uint8_t)(180.0f / (pitch_mult * form_shift));
                if (d1 < 14u) d1 = 14u; if (d1 > 240u) d1 = 240u;
                float fb = tr->reso_buf[(uint8_t)(tr->reso_wr - d1)];
                tr->reso_lp += 0.45f * (fb - tr->reso_lp);
                float reso_amt = 0.72f + (float)tr->k[1] * 0.0026f;
                float v_out = fm_tanhf(exc * 0.65f + tr->reso_lp * reso_amt);
                tr->reso_buf[tr->reso_wr++] = v_out;
                float chd = tr->reso_buf[(uint8_t)(tr->reso_wr - (d1 * 2u / 3u))] * ((float)tr->k[3] * 0.008f);
                sig_l = v_out; sig_r = v_out * 0.8f + chd;
            }

"""
c = c[:s0] + vocoder_code + c[s1:]

# 3. Fix native pitch/speed right in the middle (+0.5 oct from previous -> 0.72f)
c = c.replace("float sr_ratio = (float)m->sr * (0.5f / 44100.0f);", "float sr_ratio = (float)m->sr * (0.72f / 44100.0f);")

# 4. Enable ALL 27 keys (F3..G5, indices 0..26 so last 3 notes F, F#, G play!)
c = c.replace("static uint16_t held_keys_mask = 0;", "static uint32_t held_keys_mask = 0;")
c = c.replace("held_keys_mask = (uint16_t)(pool & 0xFFFFu);", "held_keys_mask = pool & 0x07FFFFFFu;")
c = c.replace("for (int k = 23; k >= 0; k--)", "for (int k = 26; k >= 0; k--)")
c = c.replace("if (T[trk].engine == 3 || T[trk].engine == 5)", "if (T[trk].engine == 3)")

# 5. Live playhead cursor that tracks K1 (POS / STRT) immediately in GRAIN, STRETCH, and LOOP!
old_pos_norm = """float galun_trk_pos_norm(int t) {
    uint32_t ns = GALUN_META[T[t & 3].sample % GALUN_NUM_SAMPLES].num_samples;
    return ns ? (T[t & 3].pos / (float)ns) : 0.0f;
}"""
new_pos_norm = """float galun_trk_pos_norm(int t) {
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
assert old_pos_norm in c, "old_pos_norm not found"
c = c.replace(old_pos_norm, new_pos_norm)

# Make LOOP start immediately follow K1 (STRT) when turned
old_loop = """                if (tr->pos >= end_s) tr->pos = start_s + (tr->pos - end_s);
                if (tr->pos < start_s) tr->pos = end_s - (start_s - tr->pos);"""
new_loop = """                if (tr->pos >= end_s || tr->pos < start_s) tr->pos = start_s;"""
assert old_loop in c, "old_loop not found"
c = c.replace(old_loop, new_loop)

open("app/dsp/amb.c", "w").write(c)

# 6. Update ui.c for 5 engines + clean labels
with open("app/ui.c") as f: s = f.read()
s = s.replace('(e_id == 3 ? K_PULSE : (e_id == 4 ? K_BASS : (e_id == 5 ? K_PAD : K_FROST)))', '(e_id == 3 ? K_PULSE : K_BASS)')
s = s.replace('(eng == 3 ? K_PULSE : (eng == 4 ? K_BASS : (eng == 5 ? K_PAD : K_FROST)))', '(eng == 3 ? K_PULSE : K_BASS)')
s = s.replace('{"TIME","FDBK","TONE","PTCH"},{"ATK","DEC","REV","TONE"},{"FORM","RESO","TALK","CHRD"}', '{"FORM","RESO","TALK","CHRD"}').replace('[7][4]', '[5][4]')
open("app/ui.c", "w").write(s)
print("STAGE 4 READY: 5 ENGINES + VOCODER + 27 KEYS + LIVE CURSOR + 0.72x SPEED!")
