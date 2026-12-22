import wave, glob, os, struct

INDEX_TABLE = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
STEP_TABLE = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
]

def encode_adpcm(pcm):
    pred = 0; step_idx = 0; out = bytearray(); low_nibble = None
    for s in pcm:
        diff = s - pred
        sign = 8 if diff < 0 else 0
        if diff < 0: diff = -diff
        step = STEP_TABLE[step_idx]; delta = 0; vpdiff = step >> 3
        if diff >= step: delta |= 4; diff -= step; vpdiff += step
        step >>= 1
        if diff >= step: delta |= 2; diff -= step; vpdiff += step
        step >>= 1
        if diff >= step: delta |= 1; vpdiff += step
        pred = max(-32768, min(32767, pred - vpdiff if sign else pred + vpdiff))
        step_idx = max(0, min(88, step_idx + INDEX_TABLE[delta | sign]))
        nib = (delta | sign) & 0x0F
        if low_nibble is None: low_nibble = nib
        else: out.append((nib << 4) | low_nibble); low_nibble = None
    if low_nibble is not None: out.append(low_nibble)
    return bytes(out)

files = sorted(glob.glob("samples/*.wav"))
all_bytes = bytearray()
meta = []

for f in files:
    with wave.open(f, 'rb') as w:
        nframes = w.getnframes()
        raw = w.readframes(nframes)
        pcm_orig = struct.unpack(f"<{nframes}h", raw)
        fname = os.path.basename(f).lower()
        if "beat" in fname:
            sr = 16000
        elif "mir_vocal" in fname:
            sr = 22050
            pcm_orig = pcm_orig[:int(22050 * 2.0)]
            nframes = len(pcm_orig)
        else:
            sr = 19000
        ratio = 22050.0 / float(sr)
        new_len = int(nframes / ratio)
        pcm = [pcm_orig[min(nframes - 1, int(i * ratio))] for i in range(new_len)]
        enc = encode_adpcm(pcm)
        offset = len(all_bytes)
        all_bytes.extend(enc)
        name = os.path.splitext(os.path.basename(f))[0][:15]
        meta.append((name, offset, len(enc), len(pcm), sr))
        print(f"Packed {name} @ {sr}Hz: {len(pcm)} samples -> {len(enc)} bytes")

with open("app/dsp/galun_samples.h", "w") as out:
    out.write("#pragma once\n#include <stdint.h>\n\n")
    out.write(f"#define GALUN_NUM_SAMPLES {len(meta)}\n")
    out.write("typedef struct { const char *name; uint32_t offset; uint32_t byte_len; uint32_t num_samples; uint16_t sr; } galun_sample_meta_t;\n\n")
    out.write("static const galun_sample_meta_t GALUN_META[GALUN_NUM_SAMPLES] = {\n")
    for name, off, blen, ns, sr in meta:
        out.write(f'    {{"{name}", {off}u, {blen}u, {ns}u, {sr}u}},\n')
    out.write("};\n\n")
    out.write(f"static const uint8_t GALUN_BLOB[{len(all_bytes)}] = {{\n")
    for i in range(0, len(all_bytes), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in all_bytes[i:i+16])
        out.write(f"    {chunk},\n")
    out.write("};\n")

print(f"Total packed size: {len(all_bytes) / 1024:.1f} KB (target < 445 KB)")
