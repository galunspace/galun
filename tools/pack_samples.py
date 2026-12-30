import wave, glob, os, struct

# All 7 samples packed as clean 8-bit signed PCM @ 20000 Hz so ALL 7 fit in full musical phrases!
TARGET_SPECS = [
    ("forms_beat",       4.42, 108.5),  # Full 2 bars
    ("meatsmellmeat",    3.43,  70.0),  # Full 1 bar
    ("mir_vocal1",       2.00, 120.0),  # Full vocal note
    ("elektron_arp",     4.53, 106.0),  # Full 2 bars
    ("milkshake_osnova", 3.20, 150.0),  # Full 2 bars
    ("rainbow_opera",    4.10, 117.0),  # Full 2 bars
    ("angel_melody",     4.53, 106.0),  # Full 2 bars
]

files = sorted(glob.glob("samples/*.wav"))
all_pcm, meta, wave_peaks = [], [], []
TARGET_SR = 20000

for key, max_sec, bpm in TARGET_SPECS:
    matched = [f for f in files if key in os.path.basename(f).lower()]
    if not matched: continue
    with wave.open(matched[0], 'rb') as w:
        sr = w.getframerate()
        nframes = min(w.getnframes(), int(round(sr * max_sec)))
        pcm16 = struct.unpack(f"<{nframes}h", w.readframes(nframes))
        ratio = float(sr) / float(TARGET_SR)
        new_len = int(nframes / ratio)
        pcm8 = [max(-128, min(127, pcm16[min(nframes - 1, int(i * ratio))] >> 8)) for i in range(new_len)]
        offset = len(all_pcm)
        all_pcm.extend(pcm8)
        name = os.path.splitext(os.path.basename(matched[0]))[0][:11]
        chunk = max(1, len(pcm8) // 128)
        peaks = [min(22, int(max((abs(x) for x in pcm8[i*chunk:min(len(pcm8),(i+1)*chunk)]), default=0) * 22 / 128)) for i in range(128)]
        wave_peaks.append(peaks)
        meta.append((name, offset, len(pcm8), TARGET_SR, bpm))
        print(f"Packed 8-bit PCM {name}: {len(pcm8)/TARGET_SR:.2f}s ({bpm} BPM) -> {len(pcm8)/1024:.1f} KB")

with open("app/dsp/galun_samples.h", "w") as out:
    out.write("#pragma once\n#include <stdint.h>\n\n")
    out.write(f"#define GALUN_NUM_SAMPLES {len(meta)}\n")
    out.write("typedef struct { const char *name; uint32_t offset; uint32_t num_samples; uint16_t sr; float bpm; } galun_sample_meta_t;\n\n")
    out.write("static const galun_sample_meta_t GALUN_META[GALUN_NUM_SAMPLES] = {\n")
    for name, off, ns, sr, bpm in meta:
        out.write(f'    {{"{name}", {off}u, {ns}u, {sr}u, {bpm:.2f}f}},\n')
    out.write("};\n\nstatic const uint8_t GALUN_WAVE[GALUN_NUM_SAMPLES][128] = {\n")
    for pk in wave_peaks:
        out.write("    {" + ",".join(str(x) for x in pk) + "},\n")
    out.write("};\n\nstatic const int8_t GALUN_PCM[" + str(len(all_pcm)) + "] = {\n")
    for i in range(0, len(all_pcm), 24):
        out.write("    " + ", ".join(str(x) for x in all_pcm[i:i+24]) + ",\n")
    out.write("};\n")
print(f"Total 8-bit PCM (all 7 tracks!): {len(all_pcm)/1024:.1f} KB")
