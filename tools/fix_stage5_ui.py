import re
with open("app/ui.c") as f: s = f.read()

s = "extern void galun_fx_toggle(int slot);\n" + s

# 1. Button FX opens FX RACK; pressing FX again (or EDIT) toggles ON/OFF of the selected effect!
old_fx_b = """    if (b == B_FX) {
        if (ui.view == V_SPACE) galun_fx_adj_sel(1);
        else set_view(V_SPACE);
        ui.sig[0] = 0; ui.sig[1] = 0; ui.sig[2] = 0; return;
    }"""
new_fx_b = """    if (b == B_FX) {
        if (ui.view == V_SPACE) galun_fx_toggle(galun_fx_get_sel());
        else set_view(V_SPACE);
        ui.sig[0] = 0; ui.sig[1] = 0; ui.sig[2] = 0; return;
    }
    if (b == B_EDIT && ui.view == V_SPACE) {
        galun_fx_toggle(galun_fx_get_sel());
        ui.sig[0] = 0; ui.sig[1] = 0; ui.sig[2] = 0; return;
    }"""
assert old_fx_b in s, "old_fx_b not found"
s = s.replace(old_fx_b, new_fx_b)

# 2. Top header shows "FX RACK" when inside FX view (no overlap!)
old_hdr_eng = 'text_c(114, 6, &FONT_B, galun_trk_eng_name(galun_get_trk()), ec);'
new_hdr_eng = 'if (ui.view == V_SPACE) text_c(114, 6, &FONT_B, "FX RACK", K_ACC); else text_c(114, 6, &FONT_B, galun_trk_eng_name(galun_get_trk()), ec);'
assert old_hdr_eng in s, "old_hdr_eng not found"
s = s.replace(old_hdr_eng, new_hdr_eng)

# 3. Large, spacious 8-card FX Rack grid (y=32..118, 112x20 px each) with crisp ON/OFF badges!
s0 = s.index("if (ui.view == V_SPACE) {")
s1 = s.index("return;\n    }", s0) + len("return;\n    }")
new_fx_grid = """if (ui.view == V_SPACE) {
        static const char *const FXN[8] = {"FILTER", "DELAY", "REVERB", "CHORUS", "SATUR", "CRUSH", "RING", "FLANGER"};
        int sel = galun_fx_get_sel();
        for (int b = 0; b < 8; b++) {
            int col_i = b & 1, row_i = b >> 1;
            int32_t bx = 6 + col_i * 116, by = 31 + row_i * 22, bw = 112, bh = 20;
            int is_s = (b == sel), on = galun_fx_is_active(b);
            cv_round(bx, by, bw, bh, 4, is_s ? K_ACC : (on ? K_BELL_T : K_PANEL));
            cv_text(bx + 7, by + 5, &FONT_S, FXN[b], is_s ? K_BG : (on ? K_TEXT : K_DIM));
            cv_text(bx + bw - 26, by + 6, &FONT_XS, on ? "ON" : "OFF", is_s ? K_BG : (on ? K_PAD : K_DIM));
        }
        return;
    }"""
s = s[:s0] + new_fx_grid + s[s1:]

# 4. Replace "FX2" page badge above knobs with the selected FX block's name!
old_caps = 'caps(t, VIEW_NAME[ui.view], sizeof t);'
new_caps = 'if (ui.view == V_SPACE) { static const char *const FXN[8]={"FILTER","DELAY","REVERB","CHORUS","SATUR","CRUSH","RING","FLANGER"}; caps(t, FXN[galun_fx_get_sel()], sizeof t); } else caps(t, VIEW_NAME[ui.view], sizeof t);'
assert old_caps in s, "old_caps not found"
s = s.replace(old_caps, new_caps)

# 5. Smooth, stable knob step inside FX Rack (clamp step to -4..+4 so values don't jump erratically)
old_turn_fx = "galun_fx_set_val(sl, role, galun_fx_get_val(sl, role) + step);"
new_turn_fx = "int st = step > 4 ? 4 : (step < -4 ? -4 : step); galun_fx_set_val(sl, role, galun_fx_get_val(sl, role) + st);"
s = re.sub(r"galun_fx_set_val\(sl,\s*role,\s*galun_fx_get_val\(sl,\s*role\)\s*\+\s*step\);", new_turn_fx, s)

open("app/ui.c", "w").write(s)
print("STAGE 5 UI READY!")
