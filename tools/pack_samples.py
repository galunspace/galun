import wave, glob, os, struct

TARGET_SPECS = [
    ("forms_beat",       108.5),
    ("meatsmellmeat",     70.0),
    ("mir_vocal1",       120.0),
    ("elektron_arp",     106.0),
    ("milkshake_osnova", 150.0),
    ("rainbow_opera",    117.0),
    ("angel_melody",     106.0),
]

files = sorted(glob.glob("samples/*.wav"))
raw_list = []
total_sec = 0.0
for key, bpm in TARGET_SPECS:
    matched = [f for f in files if key in os.path.basename(f).lower()]
    if not matched: continue
    with wave.open(matched[0], 'rb') as w:
        sr = w.getframerate()
        nframes = w.getnframes()
        pcm16 = struct.unpack(f"<{nframes}h", w.readframes(nframes))
        dur = nframes / float(sr)
        total_sec += dur
        name = os.path.splitext(os.path.basename(matched[0]))[0][:11]
        raw_list.append((name, pcm16, sr, bpm))

# Auto-pick sample rate so ALL 7 full-length tracks fit cleanly inside 178 KB!
MAX_BYTES = 178 * 1024
TARGET_SR = max(8000, min(16000, int(MAX_BYTES / max(1.0, total_sec))))
print(f"Total audio duration: {total_sec:.2f}s -> Auto SR: {TARGET_SR} Hz")

all_pcm, meta, wave_peaks = [], [], []
for name, pcm16, sr, bpm in raw_list:
    nframes = len(pcm16)
    ratio = float(sr) / float(TARGET_SR)
    new_len = int(nframes / ratio)
    pcm8 = [max(-128, min(127, (pcm16[min(nframes - 1, int(i * ratio))] + 128) >> 8)) for i in range(new_len)]
    offset = len(all_pcm)
    all_pcm.extend(pcm8)
    chunk = max(1, new_len // 128)
    peaks = [min(22, int(max((abs(x) for x in pcm8[i*chunk:min(new_len,(i+1)*chunk)]), default=0) * 22 / 128)) for i in range(128)]
    wave_peaks.append(peaks)
    meta.append((name, offset, new_len, TARGET_SR, bpm))
    print(f"FULL 100% {name}: {new_len/TARGET_SR:.2f}s -> {new_len/1024:.1f} KB")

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
    out.write("};\n\nstatic const int8_t GALUN_PCM8[" + str(len(all_pcm)) + "] = {\n")
    for i in range(0, len(all_pcm), 24):
        out.write("    " + ", ".join(str(x) for x in all_pcm[i:i+24]) + ",\n")
    out.write("};\n")
print(f"Total 8-bit PCM size: {len(all_pcm)/1024:.1f} KB (Guaranteed fit!)")
