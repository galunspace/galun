with open("app/app.h") as f: h = f.read()
h = h.replace('#define APP_SPLASH_FG 0x3EB9u', '#define APP_SPLASH_FG 0x3EB9u\n#define APP_SPLASH_TAG 0x8410u')
open("app/app.h", "w").write(h)

with open("app/ui.c") as f: s = f.read()

# 1. Replace "BELL OCTAVE" with "OCTAVE"
s = s.replace('"BELL OCTAVE"', '"OCTAVE"')

# 2. Handle B_PLAY at the very top of button() so PLAY/STOP works immediately from FX RACK and every screen!
idx_btn = s.index("{", s.index("static void button(int b)")) + 1
play_hook = '\n    if (b == B_PLAY) { en_playing = !en_playing; en_set(P_PLAY, en_playing); ui.sig[0] = 0; ui.sig[1] = 0; ui.sig[2] = 0; return; }\n'
s = s[:idx_btn] + play_hook + s[idx_btn:]

# 3. Include FX parameter values in draw_knobs hash & force lo=0, hi=100 for V_SPACE and V_GARDEN so arcs & numbers update live!
old_h_loop = "    for (i = 0; i < 4; i++)\n        h = hash(h, (uint32_t)knob_get(VIEW_KNOB[ui.view][i]));"
new_h_loop = """    for (i = 0; i < 4; i++) {
        uint32_t kv = (ui.view == V_SPACE) ? (uint32_t)galun_fx_get_val(galun_fx_get_sel(), (int)i)
                    : (ui.view == V_GARDEN ? (uint32_t)galun_trk_kval(galun_get_trk(), (int)i) : (uint32_t)knob_get(VIEW_KNOB[ui.view][i]));
        h = hash(h, kv);
    }"""
assert old_h_loop in s, "old_h_loop not found"
s = s.replace(old_h_loop, new_h_loop)

s = s.replace("knob_range(k, &lo, &hi);", "if (ui.view == V_SPACE || ui.view == V_GARDEN) { lo = 0; hi = 100; } else knob_range(k, &lo, &hi);")

# 4. Hold the black boot splash screen for 1.2 seconds so "GALUN / GRANULAR LOOPER & FX" is clearly readable
old_splash = """    cv_begin(240, 135, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    text_c(120, 68, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 0);"""
new_splash = old_splash + "\n    { uint32_t t0 = plat_ms(); while ((uint32_t)(plat_ms() - t0) < 1200u) {} }"
assert old_splash in s, "old_splash not found"
s = s.replace(old_splash, new_splash)

open("app/ui.c", "w").write(s)
print("STAGE 7 UI FIXES READY!")
