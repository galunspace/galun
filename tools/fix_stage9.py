# 1. Define APP_SPLASH in app/app.h so the platform calls our custom full-black boot screen immediately!
with open("app/app.h") as f: h = f.read()
h = h.replace('#define APP_SPLASH_BG 0x0000u\n#define APP_SPLASH_FG 0x3EB9u', '#define APP_SPLASH\nvoid app_splash(void);')
open("app/app.h", "w").write(h)

# 2. Start in STOP mode (en_playing = 0) at boot & export en_is_playing() in app/dsp/amb.c
with open("app/dsp/amb.c") as f: c = f.read()
c = c.replace("volatile uint8_t en_playing = 1,", "volatile uint8_t en_playing = 0,")
c = c.replace("en_playing = 1; en_frozen = 0;", "en_playing = 0; en_frozen = 0;")
c = c.replace("void galun_toggle_play(void) { en_playing = !en_playing; }",
              "int galun_is_playing(void) { return en_playing ? 1 : 0; }\nvoid galun_toggle_play(void) { en_play(!en_playing); }")
open("app/dsp/amb.c", "w").write(c)

# 3. Implement app_splash() in app/ui.c & make B_PLAY toggle en_playing directly on the very first press!
with open("app/ui.c") as f: s = f.read()
s = "extern int galun_is_playing(void);\nextern void galun_toggle_play(void);\n" + s

# Replace duplicate splash inside ui_init with proper platform app_splash() hook
old_ui_sp = """    cv_begin(240, 68, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    cv_blit(0, 0);
    cv_begin(240, 67, K_BG);
    text_c(120, 4, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 68);
    { uint32_t t0 = plat_ms(); while ((uint32_t)(plat_ms() - t0) < 1200u) {} }"""
assert old_ui_sp in s, "old_ui_sp not found"
s = s.replace(old_ui_sp, "")

app_splash_fn = """void app_splash(void)
{
    cv_begin(240, 68, K_BG);
    text_c(120, 44, &FONT_B, "GALUN", K_ACC);
    cv_blit(0, 0);
    cv_begin(240, 67, K_BG);
    text_c(120, 4, &FONT_XS, "GRANULAR LOOPER & FX", K_DIM);
    cv_blit(0, 68);
    { uint32_t t0 = plat_ms(); while ((uint32_t)(plat_ms() - t0) < 1200u) {} }
}

void ui_init(void)"""
s = s.replace("void ui_init(void)", app_splash_fn)

# Make case B_PLAY call galun_toggle_play() directly so first press PLAY starts and next press STOP stops immediately!
s = s.replace("case B_PLAY: ui.sig[0]=ui.sig[1]=ui.sig[2]=0;",
              "case B_PLAY: galun_toggle_play(); ui.sig[0]=ui.sig[1]=ui.sig[2]=0; say(galun_is_playing() ? \"PLAY\" : \"STOP\", \"\"); break;")

open("app/ui.c", "w").write(s)
print("STAGE 9 READY: FULL BLACK APP_SPLASH + BOOT IN STOP + INSTANT PLAY/STOP!")
