#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""WT-2 user wavetables (rc25, card #1462): a wavetable .wav (several single-cycle frames one after another, the way most wavetable
packs are made) to the frames the packer takes.

    wt_wav2frames.py IN.wav OUT.bin [--frame 2048]
    wt_pack_tool --one OUT.bin NAME OUT.wtb          (tools/wavetables/wt_pack_tool.c)
    wt_send.py put ID OUT.wtb

IN.wav: 16, 24 or 32 bit integer or 32 bit float, any rate (the rate does not matter: a frame is one cycle); the first channel is used.
--frame: the samples in one cycle of the file (default 2048; a file that is not a whole number of frames is refused). More than 16 frames:
16 evenly spaced ones are kept. Each frame is cut to its harmonics 1 to 127 (all the keyboard's oscillator uses) and rebuilt at 512
samples, so a frame of 2048 or 4096 needs no filtering first. The loudest sample of the table becomes 32000. Standard library only."""
import cmath, math, struct, sys


def read_wav(path):
    d = open(path, 'rb').read()
    if d[:4] != b'RIFF' or d[8:12] != b'WAVE':
        raise SystemExit('%s: not a WAV file' % path)
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(d):
        tag, n = d[pos:pos + 4], struct.unpack('<I', d[pos + 4:pos + 8])[0]
        body = d[pos + 8:pos + 8 + n]
        if tag == b'fmt ':
            fmt = struct.unpack('<HHIIHH', body[:16])
            if fmt[0] == 0xFFFE and len(body) >= 26:
                fmt = (struct.unpack('<H', body[24:26])[0],) + fmt[1:]
        elif tag == b'data':
            data = body
        pos += 8 + n + (n & 1)
    if not fmt or data is None:
        raise SystemExit('%s: no fmt or data chunk' % path)
    tag, ch, _, _, _, bits = fmt
    step = bits // 8 * ch
    out = []
    for i in range(0, len(data) - step + 1, step):
        s = data[i:i + bits // 8]
        if tag == 1 and bits == 16: v = struct.unpack('<h', s)[0] / 32768.0
        elif tag == 1 and bits == 24: v = int.from_bytes(s, 'little', signed=True) / 8388608.0
        elif tag == 1 and bits == 32: v = struct.unpack('<i', s)[0] / 2147483648.0
        elif tag == 3 and bits == 32: v = struct.unpack('<f', s)[0]
        else: raise SystemExit('%s: format %d with %d bits is not supported' % (path, tag, bits))
        out.append(v)
    return out


def frame_to_512(x):
    L = len(x)
    kmax = min(127, L // 2 - 1)
    w = [cmath.exp(-2j * math.pi * i / L) for i in range(L)]
    y = [0.0] * 512
    for k in range(1, kmax + 1):
        c = sum(x[n] * w[(k * n) % L] for n in range(L)) * 2 / L      # x = sum |c| cos(k t + arg c)
        a, p = abs(c), cmath.phase(c)
        for n in range(512):
            y[n] += a * math.cos(2 * math.pi * k * n / 512 + p)
    return y


def main(argv):
    frame = 2048
    if '--frame' in argv:
        i = argv.index('--frame'); frame = int(argv[i + 1]); del argv[i:i + 2]
    if len(argv) != 3:
        raise SystemExit(__doc__)
    x = read_wav(argv[1])
    if frame < 64 or len(x) % frame or len(x) // frame < 1:
        raise SystemExit('%s has %d samples: not a whole number of frames of %d (use --frame)' % (argv[1], len(x), frame))
    n = len(x) // frame
    keep = list(range(n)) if n <= 16 else sorted({round(i * (n - 1) / 15) for i in range(16)})
    frames = [frame_to_512(x[k * frame:(k + 1) * frame]) for k in keep]
    peak = max(max(abs(v) for v in f) for f in frames) or 1.0
    with open(argv[2], 'wb') as o:
        for f in frames:
            o.write(struct.pack('<512h', *[max(-32768, min(32767, round(v * 32000 / peak))) for v in f]))
    print('%d of %d frames, %d samples each, written to %s' % (len(frames), n, 512, argv[2]))


if __name__ == '__main__':
    main(sys.argv)
