import wave, glob, os, struct

SPECS = [("forms_beat", 2.212, 108.5), ("meatsmellmeat", 3.429, 70.0), ("elektron_arp", 2.264, 106.0), ("milkshake_osnova", 99.0, 150.0), ("angel_melody", 11.50, 106.0)]
files = sorted(glob.glob("samples/*.wav"))
raw, tot = [], 0.0
for k, ms, bpm in SPECS:
    m = [f for f in files if k in os.path.basename(f).lower()]
    if not m: continue
    with wave.open(m[0], 'rb') as w:
        sr = w.getframerate(); nf = min(w.getnframes(), int(round(sr * ms)))
        p16 = list(struct.unpack(f"<{nf}h", w.readframes(nf)))
        tot += len(p16) / float(sr)
        raw.append((os.path.splitext(os.path.basename(m[0]))[0][:11], p16, sr, bpm))

SR = max(10000, min(22050, int((425 * 1024 * 2 / 3) / max(1.0, tot))))
pb, meta, wp = bytearray(), [], []
for nm, p16, sr, bpm in raw:
    r = float(sr) / float(SR); nl = (int(len(p16) / r)) & ~1
    p12 = [max(-2048, min(2047, (p16[min(len(p16)-1, int(i*r))] + 8) >> 4)) for i in range(nl)]
    off = len(pb)
    for i in range(0, nl, 2):
        u0, u1 = p12[i] & 0xFFF, p12[i+1] & 0xFFF
        pb.extend([u0 & 0xFF, ((u0 >> 8) & 0x0F) | ((u1 & 0x0F) << 4), (u1 >> 4) & 0xFF])
    ch = max(1, nl // 128)
    wp.append([min(22, int(max((abs(x) for x in p12[i*ch:min(nl,(i+1)*ch)]), default=0)*22/2048)) for i in range(128)])
    meta.append((nm, off, nl, SR, bpm))
    print(f"12-BIT {nm}: {nl/SR:.2f}s @ {SR}Hz -> {(nl*3//2)/1024:.1f} KB")

with open("app/dsp/galun_samples.h", "w") as out:
    out.write(f"#pragma once\n#include <stdint.h>\n#define GALUN_NUM_SAMPLES {len(meta)}\ntypedef struct {{ const char *name; uint32_t offset; uint32_t num_samples; uint16_t sr; float bpm; }} galun_sample_meta_t;\nstatic const galun_sample_meta_t GALUN_META[GALUN_NUM_SAMPLES] = {{\n")
    for nm, off, nl, sr, bpm in meta: out.write(f'    {{"{nm}", {off}u, {nl}u, {sr}u, {bpm:.2f}f}},\n')
    out.write("};\nstatic const uint8_t GALUN_WAVE[GALUN_NUM_SAMPLES][128] = {\n")
    for pk in wp: out.write("    {" + ",".join(str(x) for x in pk) + "},\n")
    out.write(f"}};\nstatic const uint8_t GALUN_PCM12[{len(pb)}] = {{\n")
    for i in range(0, len(pb), 24): out.write("    " + ", ".join(f"0x{b:02x}" for b in pb[i:i+24]) + ",\n")
    out.write("};\n")
print(f"Total 12-bit Studio PCM: {len(pb)/1024:.1f} KB")
