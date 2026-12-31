with open("app/dsp/amb.c") as f: c = f.read()

# 1. Update engine names to 7 engines
c = c.replace('const char *const GALUN_ENG_NAME[6] = {"GRAIN", "STRETCH", "LOOP", "SLICE", "RESO", "WAVE"};',
              'const char *const GALUN_ENG_NAME[7] = {"GRAIN", "STRETCH", "LOOP", "SLICE", "DUB", "CHOP", "VOCODER"};')
c = c.replace('% 6', '% 7').replace('+ 5)) % 7', '+ 6)) % 7')

# 2. Expand k_eng to 7 engines & set default speed/scan = 50 across all tracks
c = c.replace('uint8_t k_eng[6][4];', 'uint8_t k_eng[7][4];')
c = c.replace('uint8_t dk[6][4]={{35,45,65,30},{20,30,65,50},{0,100,22,0},{50,50,75,0},{60,75,65,35},{25,40,20,30}};for(int e=0;e<6;e++)',
              'uint8_t dk[7][4]={{35,45,65,30},{20,30,65,50},{0,100,50,0},{50,50,75,0},{45,65,55,50},{5,60,0,75},{40,65,50,35}};for(int e=0;e<7;e++)')
c = c.replace('{"GalunInit", {0, 100, 22, 0,', '{"GalunInit", {0, 100, 50, 0,')
c = c.replace('T[t].scan = 22;', 'T[t].scan = 50;')
c = c.replace('T[1].scan = 22;', 'T[1].scan = 50;')
c = c.replace('T[2].scan = 22;', 'T[2].scan = 50;')
c = c.replace('/ 22.0f', '/ 50.0f').replace('- 22.0f', '- 50.0f')

# 3. Full keyboard (all 24 keys) anchored at C (key 7 = C = 0 semitones, key 0 = F = -7 semitones) + Chop/Slice trigger even when stopped!
old_pool = """void en_pool(uint32_t pool) {
    held_keys_mask = (uint16_t)(pool & 0x0FFFu);
    int found = -1;
    for (int k = 11; k >= 0; k--) {
        if (pool & (1u << k)) { found = k; break; }
    }
    if (found >= 0 && found != active_key) {
        int trk = galun_get_trk();
        if (T[trk].engine == 3) {
            int slices = 4 + (T[trk].k[0] * 12) / 100;
            uint32_t ns = GALUN_META[T[trk].sample % GALUN_NUM_SAMPLES].num_samples;
            T[trk].pos = (float)((found % slices) * (ns / (uint32_t)slices));
        } else {
            T[trk].pitch_semi = (int8_t)found;
            if (T[trk].engine == 2) T[trk].pos = (float)(T[trk].k[0] * 0.01f * GALUN_META[T[trk].sample % GALUN_NUM_SAMPLES].num_samples);
        }
        T[trk].env_stage = 1; T[trk].env_val = 0.0f;
        if (seq_rec_mode && T[trk].seq_len < 16) {
            T[trk].seq_notes[T[trk].seq_len++] = (int8_t)found;
        }
    }
    active_key = found;
}"""

new_pool = """void en_pool(uint32_t pool) {
    held_keys_mask = (uint16_t)(pool & 0xFFFFu);
    int found = -1;
    for (int k = 23; k >= 0; k--) {
        if (pool & (1u << k)) { found = k; break; }
    }
    if (found >= 0 && found != active_key) {
        int trk = galun_get_trk();
        uint32_t ns = GALUN_META[T[trk].sample % GALUN_NUM_SAMPLES].num_samples;
        if (T[trk].engine == 3 || T[trk].engine == 5) {
            int slices = (T[trk].engine == 5) ? 16 : (4 + (T[trk].k[0] * 12) / 100);
            T[trk].pos = (float)((found % slices) * (ns / (uint32_t)slices));
        } else {
            T[trk].pitch_semi = (int8_t)(found - 7); /* Key 0 (F) = -7, Key 7 (C) = 0 native pitch! */
            if (T[trk].engine == 2) T[trk].pos = (float)(T[trk].k[0] * 0.01f * ns);
        }
        T[trk].env_stage = 1; T[trk].env_val = 1.0f;
        if (seq_rec_mode && T[trk].seq_len < 16) {
            T[trk].seq_notes[T[trk].seq_len++] = (int8_t)(found - 7);
        }
    }
    active_key = found;
}"""

assert old_pool in c, "old_pool not found"
c = c.replace(old_pool, new_pool)

# 4. Drop base pitch by -1 octave (0.5f) so speed 50 = true 1.0x native sample rate, and keep engine alive when stopped!
c = c.replace("float sr_ratio = (float)m->sr * (1.0f / 44100.0f);", "float sr_ratio = (float)m->sr * (0.5f / 44100.0f);")
c = c.replace("if (!en_playing) {\n            out_lr[i * 2u] = 0; out_lr[i * 2u + 1u] = 0;\n            continue;\n        }",
              "int live_hold = (en_playing || active_key >= 0); if (!live_hold) { out_lr[i * 2u] = 0; out_lr[i * 2u + 1u] = 0; continue; }")
c = c.replace("if (en_frozen) spd = 0.0f;", "if (en_frozen || (!en_playing && active_key < 0)) spd = 0.0f;")
c = c.replace("(en_frozen ? 0.0f : 1.0f)", "((en_frozen || (!en_playing && active_key < 0)) ? 0.0f : 1.0f)")

# 5. Replace RESO (4) and WAVE (5) with DUB (4), CHOP (5), VOCODER (6)
s0 = c.index("            else if (tr->engine == 4) {")
s1 = c.index("            float v_gain = (float)tr->vol * 0.01f;")

new_engines = """            else if (tr->engine == 4) {
                /* ENGINE 4: DUB (Tape Dub Delay: K1=Time, K2=Fdbk, K3=Tone, K4=PitchShift) */
                float dir = (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : ((float)tr->scan / 50.0f)));
                if (en_frozen || (!en_playing && active_key < 0)) dir = 0.0f;
                tr->pos += sr_ratio * pitch_mult * dir;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                float dry = read_pcm_lerp(tr->sample, tr->pos);

                uint32_t d_tap = 200u + (uint32_t)tr->k[0] * 38u;
                float fdbk = (float)tr->k[1] * 0.0088f;
                float tone = 0.1f + (float)tr->k[2] * 0.0085f;
                float wet = dly_l[(dly_wr - d_tap) & DLY_MASK];
                tr->reso_lp += tone * (wet - tr->reso_lp);
                float dub_out = dry + tr->reso_lp * fdbk;
                dly_l[dly_wr] = fm_tanhf(dub_out * (0.8f + (float)tr->k[3] * 0.01f));
                sig_l = sig_r = dry * 0.7f + tr->reso_lp * 0.65f;
            }
            else if (tr->engine == 5) {
                /* ENGINE 5: CHOP (MPC Pad Chops: K1=Atk, K2=Dec, K3=Rev, K4=Tone) */
                float rev = (tr->k[2] > 50 || tr->scan < 0) ? -1.0f : 1.0f;
                if (en_frozen || (!en_playing && active_key < 0)) rev = 0.0f;
                tr->pos += sr_ratio * pitch_mult * rev;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                float dec_rate = 0.9992f + (float)tr->k[1] * 0.0000079f;
                if (active_key < 0 && !en_playing) tr->env_val *= dec_rate;
                else if (tr->env_val < 1.0f) tr->env_val += 0.005f + (100 - tr->k[0]) * 0.001f;
                if (tr->env_val > 1.0f) tr->env_val = 1.0f;
                float raw_c = read_pcm_lerp(tr->sample, tr->pos) * tr->env_val;
                float flt = 0.15f + (float)tr->k[3] * 0.0085f;
                tr->reso_lp += flt * (raw_c - tr->reso_lp);
                sig_l = sig_r = tr->reso_lp;
            }
            else {
                /* ENGINE 6: VOCODER (Formant + Resonator: K1=Formant, K2=Reso, K3=Talk, K4=Chord) */
                float dir = (tr->scan < 0 ? -1.0f : (tr->scan == 0 ? 0.0f : ((float)tr->scan / 50.0f)));
                if (en_frozen || (!en_playing && active_key < 0)) dir = 0.0f;
                tr->pos += sr_ratio * dir;
                while (tr->pos >= (float)m->num_samples) tr->pos -= (float)m->num_samples;
                while (tr->pos < 0.0f) tr->pos += (float)m->num_samples;
                float exc = read_pcm_lerp(tr->sample, tr->pos);

                /* Formant vowel shift via modulated resonator taps */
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

c = c[:s0] + new_engines + c[s1:]
open("app/dsp/amb.c", "w").write(c)
print("7 ENGINES + FULL KEYBOARD FROM C + SPEED 50 (-1 OCT) READY!")
