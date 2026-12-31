import wave, glob, os, struct

# 5 core samples (removed rainbow_opera & mir_vocal1) -> high SR 12-bit studio PCM!
TARGET_SPECS = [
    ("forms_beat",       108.5),
    ("meatsmellmeat",     70.0),
    ("elektron_arp",     106.0),
    ("milkshake_osnova", 150.0),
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
        pcm16 = list(struct.unpack(f"<{nframes}h", w.readframes(nframes)))
        while len(pcm16) > sr // 2 and abs(pcm16[-1]) < 400:
            pcm16.pop()
        dur = len(pcm16) / float(sr)
        total_sec += dur
        name = os.path.splitext(os.path.basename(matched[0]))[0][:11]
        raw_list.append((name, pcm16, sr, bpm))

# 1.5 bytes per sample (12-bit studio PCM), fit cleanly inside 155 KB
MAX_BYTES = 155 * 1024
TARGET_SR = max(10000, min(22050, int((MAX_BYTES * 2 / 3) / max(1.0, total_sec))))
print(f"5 core tracks ({total_sec:.2f}s) -> Studio 12-bit PCM @ {TARGET_SR} Hz")

packed_bytes, meta, wave_peaks = bytearray(), [], []
for name, pcm16, sr, bpm in raw_list:
    nframes = len(pcm16)
    ratio = float(sr) / float(TARGET_SR)
    new_len = (int(nframes / ratio)) & ~1
    pcm12 = [max(-2048, min(2047, (pcm16[min(nframes - 1, int(i * ratio))] + 8) >> 4)) for i in range(new_len)]
    offset = len(packed_bytes)
    for i in range(0, new_len, 2):
        u0, u1 = pcm12[i] & 0xFFF, pcm12[i + 1] & 0xFFF
        packed_bytes.append(u0 & 0xFF)
        packed_bytes.append(((u0 >> 8) & 0x0F) | ((u1 & 0x0F) << 4))
        packed_bytes.append((u1 >> 4) & 0xFF)
    chunk = max(1, new_len // 128)
    peaks = [min(22, int(max((abs(x) for x in pcm12[i*chunk:min(new_len,(i+1)*chunk)]), default=0) * 22 / 2048)) for i in range(128)]
    wave_peaks.append(peaks)
    meta.append((name, offset, new_len, TARGET_SR, bpm))
    print(f"STUDIO 12-BIT {name}: {new_len/TARGET_SR:.2f}s @ {TARGET_SR}Hz -> {(new_len*3//2)/1024:.1f} KB")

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
print(f"Total 12-bit Studio PCM: {len(packed_bytes)/1024:.1f} KB")
