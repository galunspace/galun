import wave, glob, os, struct

TARGET_SPECS = [
    ("forms_beat", 1.80),
    ("meatsmellmeat", 1.50),
    ("mir_vocal1", 0.80),
    ("elektron_arp", 1.20),
    ("milkshake_osnova", 1.40),
    ("rainbow_opera", 1.70),
    ("angel_melody", 1.70),
]

files = sorted(glob.glob("samples/*.wav"))
all_pcm = []
meta = []
wave_peaks = []

for key, max_sec in TARGET_SPECS:
    matched = [f for f in files if key in os.path.basename(f).lower()]
    if not matched:
        continue
    f = matched[0]
    with wave.open(f, 'rb') as w:
        sr = w.getframerate()
        nframes = min(w.getnframes(), int(sr * max_sec))
        raw = w.readframes(nframes)
        pcm = list(struct.unpack(f"<{nframes}h", raw))
        offset = len(all_pcm)
        all_pcm.extend(pcm)
        name = os.path.splitext(os.path.basename(f))[0][:12]
        peaks = []
        chunk = max(1, len(pcm) // 128)
        for i in range(128):
            seg = pcm[i * chunk : min(len(pcm), (i + 1) * chunk)]
            pk = max((abs(x) for x in seg), default=0)
            peaks.append(min(22, int(pk * 22 / 32768)))
        wave_peaks.append(peaks)
        bpm = 108.5 if "forms" in key else (70.0 if "meat" in key else (117.0 if "rainbow" in key else (106.0 if ("angel" in key or "elektron" in key) else (150.0 if "milkshake" in key else 120.0))))
        meta.append((name, offset, len(pcm), sr, bpm))
        print(f"Packed 16-bit PCM {name}: {len(pcm)} samples ({len(pcm)/sr:.2f}s) -> {len(pcm)*2/1024:.1f} KB")

with open("app/dsp/galun_samples.h", "w") as out:
    out.write("#pragma once\n#include <stdint.h>\n\n")
    out.write(f"#define GALUN_NUM_SAMPLES {len(meta)}\n")
    out.write("typedef struct { const char *name; uint32_t offset; uint32_t num_samples; uint16_t sr; float bpm; } galun_sample_meta_t;\n\n")
    out.write("static const galun_sample_meta_t GALUN_META[GALUN_NUM_SAMPLES] = {\n")
    for name, off, ns, sr, bpm in meta:
        out.write(f'    {{"{name}", {off}u, {ns}u, {sr}u, {bpm:.2f}f}},\n')
    out.write("};\n\n")
    out.write(f"static const uint8_t GALUN_WAVE[GALUN_NUM_SAMPLES][128] = {{\n")
    for pk in wave_peaks:
        out.write("    {" + ",".join(str(x) for x in pk) + "},\n")
    out.write("};\n\n")
    out.write(f"static const int16_t GALUN_PCM[{len(all_pcm)}] = {{\n")
    for i in range(0, len(all_pcm), 16):
        chunk = ", ".join(str(x) for x in all_pcm[i:i+16])
        out.write(f"    {chunk},\n")
    out.write("};\n")

print(f"Total 16-bit PCM size: {len(all_pcm) * 2 / 1024:.1f} KB")
