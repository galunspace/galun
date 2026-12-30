import wave, glob, os, struct

# All 7 samples packed as clean 12-bit studio PCM (2 samples -> 3 bytes) @ 20000 Hz!
TARGET_SPECS = [
    ("forms_beat",       2.212, 108.5),  # Full 2 bars
    ("meatsmellmeat",    3.43,  70.0),  # Full 1 bar
    ("mir_vocal1",       1.500, 120.0),  # Clean sustained vocal note
    ("elektron_arp",     2.264, 106.0),  # Full 2 bars
    ("milkshake_osnova", 1.5000, 150.0),  # Full 2 bars
    ("rainbow_opera",    2.051, 117.0),  # Full 2 bars
    ("angel_melody",     2.264, 106.0),  # Full 2 bars
]

files = sorted(glob.glob("samples/*.wav"))
packed_bytes, meta, wave_peaks = bytearray(), [], []
TARGET_SR = 18000

for key, max_sec, bpm in TARGET_SPECS:
    matched = [f for f in files if key in os.path.basename(f).lower()]
    if not matched: continue
    with wave.open(matched[0], 'rb') as w:
        sr = w.getframerate()
        nframes = min(w.getnframes(), int(round(sr * max_sec)))
        pcm16 = struct.unpack(f"<{nframes}h", w.readframes(nframes))
        ratio = float(sr) / float(TARGET_SR)
        new_len = (int(nframes / ratio)) & ~1
        pcm12 = [max(-2048, min(2047, (pcm16[min(nframes - 1, int(i * ratio))] + 8) >> 4)) for i in range(new_len)]
        offset = len(packed_bytes)
        for i in range(0, new_len, 2):
            u0 = pcm12[i] & 0xFFF
            u1 = pcm12[i + 1] & 0xFFF
            packed_bytes.append(u0 & 0xFF)
            packed_bytes.append(((u0 >> 8) & 0x0F) | ((u1 & 0x0F) << 4))
            packed_bytes.append((u1 >> 4) & 0xFF)
        name = os.path.splitext(os.path.basename(matched[0]))[0][:11]
        chunk = max(1, new_len // 128)
        peaks = [min(22, int(max((abs(x) for x in pcm12[i*chunk:min(new_len,(i+1)*chunk)]), default=0) * 22 / 2048)) for i in range(128)]
        wave_peaks.append(peaks)
        meta.append((name, offset, new_len, TARGET_SR, bpm))
        print(f"Packed 12-bit Studio PCM {name}: {new_len/TARGET_SR:.2f}s ({bpm} BPM) -> {(new_len*3//2)/1024:.1f} KB")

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
    out.write("};\n\nstatic const uint8_t GALUN_PCM12[" + str(len(packed_bytes)) + "] = {\n")
    for i in range(0, len(packed_bytes), 24):
        out.write("    " + ", ".join(f"0x{b:02x}" for b in packed_bytes[i:i+24]) + ",\n")
    out.write("};\n")
print(f"Total 12-bit Studio PCM (all 7 tracks!): {len(packed_bytes)/1024:.1f} KB")
