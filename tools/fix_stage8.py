with open("app/ui.c") as f: s = f.read()

# 1. Fix knob_set() so OCTAVE keeps its true -2..+2 range (never clamped to 0..100!)
old_ks = """static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_CPU || k == K_NONE)
        return;
    if (ui.view == V_SPACE || ui.view == V_GARDEN) { lo = 0; hi = 100; } else knob_range(k, &lo, &hi);"""
new_ks = """static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_CPU || k == K_NONE)
        return;
    knob_range(k, &lo, &hi);"""
assert old_ks in s, "old_ks not found"
s = s.replace(old_ks, new_ks)

# 2. Replace "GROWING" / "RESTING" with clean "PLAY" / "STOP"
s = s.replace('"GROWING"', '"PLAY"').replace('"RESTING"', '"STOP"')

# 3. Fix draw_knobs() so V_SPACE (FX Rack) reads & displays galun_fx_get_val(sel, i) (0..100) live!
s0 = s.index("static void draw_knobs(void)")
s1 = s.index("\n}\n", s0) + 3
dk_block = s[s0:s1]
dk_block = dk_block.replace("v = knob_get(k);",
    "v = (ui.view == V_SPACE) ? galun_fx_get_val(galun_fx_get_sel(), (int)i) : (ui.view == V_GARDEN ? galun_trk_kval(galun_get_trk(), (int)i) : knob_get(k));")
dk_block = dk_block.replace("knob_text(k, t);",
    "if (ui.view == V_SPACE || ui.view == V_GARDEN) itoa_u((uint32_t)v, t); else knob_text(k, t);")
s = s[:s0] + dk_block + s[s1:]

# 4. Full-screen black boot splash (both top y=0 and bottom y=68 halves!)
old_sp = """    cv_begin(240, 135, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    text_c(120, 68, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 0);"""
new_sp = """    cv_begin(240, 68, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    cv_blit(0, 0);
    cv_begin(240, 67, K_BG);
    text_c(120, 4, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 68);"""
assert old_sp in s, "old_sp not found"
s = s.replace(old_sp, new_sp)

open("app/ui.c", "w").write(s)
print("ALL 4 STAGE 8 FIXES APPLIED!")
