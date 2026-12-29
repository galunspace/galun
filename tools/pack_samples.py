import wave, glob, os, struct

# Exact musical bar durations so loops never jump or drift off beat!
TARGET_SPECS = [
    ("forms_beat",    60.0 / 108.5 * 4.0, 108.5),  # Exact 1 bar (4 beats) = 2.212s
    ("meatsmellmeat", 60.0 / 70.0 * 2.0,   70.0),  # Exact 1/2 bar (2 beats) = 1.714s
    ("rainbow_opera", 60.0 / 117.0 * 4.0, 117.0),  # Exact 1 bar (4 beats) = 2.051s
    ("angel_melody",  60.0 / 106.0 * 4.0, 106.0),  # Exact 1 bar (4 beats) = 2.264s
    ("mir_vocal1",    1.50,               120.0),  # 1.500s clean sustained vocal note
]

files = sorted(glob.glob("samples/*.wav"))
all_pcm, meta, wave_peaks = [], [], []

for key, exact_sec, bpm in TARGET_SPECS:
    matched = [f for f in files if key in os.path.basename(f).lower()]
    if not matched: continue
    with wave.open(matched[0], 'rb') as w:
        sr = w.getframerate()
        nframes = min(w.getnframes(), int(round(sr * exact_sec)))
        pcm = list(struct.unpack(f"<{nframes}h", w.readframes(nframes)))
        offset = len(all_pcm)
        all_pcm.extend(pcm)
        name = os.path.splitext(os.path.basename(matched[0]))[0][:11]
        chunk = max(1, len(pcm) // 128)
        peaks = [min(22, int(max((abs(x) for x in pcm[i*chunk:min(len(pcm),(i+1)*chunk)]), default=0) * 22 / 32768)) for i in range(128)]
        wave_peaks.append(peaks)
        meta.append((name, offset, len(pcm), sr, bpm))
        print(f"Packed {name}: {len(pcm)/sr:.3f}s ({bpm} BPM) -> {len(pcm)*2/1024:.1f} KB")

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
    out.write("};\n\nstatic const int16_t GALUN_PCM[" + str(len(all_pcm)) + "] = {\n")
    for i in range(0, len(all_pcm), 16):
        out.write("    " + ", ".join(str(x) for x in all_pcm[i:i+16]) + ",\n")
    out.write("};\n")
print(f"Total 16-bit PCM: {len(all_pcm)*2/1024:.1f} KB")
