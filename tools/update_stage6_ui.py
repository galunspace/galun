with open("app/ui.c") as f: s = f.read()

# 1. Fix turn(int role, int k, int32_t e) in FX RACK: use third arg 'e' (delta) with accel(), remove broken line 260!
s0 = s.index("static void turn(int role, int k, int32_t e)")
s1 = s.index("    int lo, hi;", s0)
clean_turn = """static void turn(int role, int k, int32_t e)
{
    if (ui.view == V_SPACE && role >= 0 && role < 4) {
        if (!e) return;
        int slot = galun_fx_get_sel();
        int step = accel(role, e, 100);
        galun_fx_set_val(slot, role, galun_fx_get_val(slot, role) + step);
        ui.touched = (int8_t)role; ui.touch_until = plat_ms() + 1200u;
        ui.sig[1] = 0; ui.sig[2] = 0;
        return;
    }

"""
s = s[:s0] + clean_turn + s[s1:]

# 2. Top header: remove GALUN badge & show FULL sample name on the left (or "FX RACK" when in FX view)
old_hdr_galun = """        w = text_w(&FONT_B, "GALUN") + 12;   /* the piece, in a coral tag */
        cv_round(4, 4, w, 20, 6, K_TEXT);
        cv_text(10, 6, &FONT_B, "GALUN", K_BG);
        {
            int e_id = galun_trk_engine(galun_get_trk());
            uint16_t ec = (e_id == 0) ? K_ACC : (e_id == 1 ? K_FROST : (e_id == 2 ? K_PAD : (e_id == 3 ? K_PULSE : (e_id == 4 ? K_BASS : K_FROST))));
            if (ui.view == V_SPACE) text_c(114, 6, &FONT_B, "FX RACK", K_ACC); else text_c(114, 6, &FONT_B, galun_trk_eng_name(galun_get_trk()), ec);
        }"""

new_hdr_sample = """        if (ui.view == V_SPACE) {
            cv_round(6, 4, 76, 20, 5, K_ACC);
            cv_text(12, 6, &FONT_B, "FX RACK", K_BG);
        } else {
            const char *snm = galun_trk_smp_name(galun_get_trk());
            cv_text(8, 7, &FONT_S, snm, galun_is_seq_rec() ? K_PULSE : K_TEXT);
        }"""

assert old_hdr_galun in s, "old_hdr_galun not found"
s = s.replace(old_hdr_galun, new_hdr_sample)

# Include sample & engine in header redraw hash so header updates immediately when sample changes!
s = s.replace("(uint32_t)proj.par[P_TEMPO] |",
              "(uint32_t)proj.par[P_TEMPO] | ((uint32_t)galun_trk_sample(galun_get_trk()) << 16) | ((uint32_t)ui.view << 20) |")

# 3. In draw_ring: place large bold ENGINE name on the right of Track pills T1..T4 (where sample name used to be)
old_smp_row = """    const char *snm = galun_trk_smp_name(trk);
    int32_t sw = text_w(&FONT_S, snm);
    cv_text(232 - sw, 32, &FONT_S, snm, galun_is_seq_rec() ? K_PULSE : K_TEXT);"""

new_eng_row = """    const char *enm = galun_trk_eng_name(trk);
    int32_t ew = text_w(&FONT_B, enm);
    cv_text(232 - ew, 30, &FONT_B, enm, col);"""

assert old_smp_row in s, "old_smp_row not found"
s = s.replace(old_smp_row, new_eng_row)

# 4. Black boot splash screen inside ui_init() ("GALUN" / "GRANULAR LOOPER & FX")
idx_ui_init = s.index("{", s.index("void ui_init(void)")) + 1
splash_code = """
    cv_begin(240, 135, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    text_c(120, 68, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 0);
"""
s = s[:idx_ui_init] + splash_code + s[idx_ui_init:]

open("app/ui.c", "w").write(s)
print("STAGE 6 UI READY: FX KNOBS FIXED + SAMPLE IN HEADER + LARGE ENGINE + BLACK SPLASH!")
