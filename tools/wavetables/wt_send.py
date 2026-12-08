#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""WT-2 user wavetables (rc25, card #1462): send your own tables to the keyboard over USB, list, read back and delete them.

    wt_send.py list
    wt_send.py put ID TABLE.wtb        ID 0..31: the table is then number 32+ID in the table menus (USER group)
    wt_send.py get ID OUT.wtb
    wt_send.py delete ID
    wt_send.py compact [--backup DIR]  gets the space of replaced and deleted tables back: reads every table, erases the area, sends them again
    wt_send.py wipe --yes              erases every user table

TABLE.wtb comes from tools/wavetables/wt_pack_tool --one (frames from wt_wav2frames.py). The messages are described in firmware/src/app/wt_usx.c.
Needs `pip install mido python-rtmidi` for the real keyboard (port: the first MIDI port with FM-1 in its name; --port NAME to choose).
--sim FLASH.img [--link PATH]: talk to the keyboard's own handler built on the Mac (tests/wt_usx_link.c) instead; used by the tests."""
import subprocess, sys, time

CHUNK = 112


def pack7(b):
    o = bytearray()
    for i in range(0, len(b), 7):
        g = b[i:i + 7]
        o.append(sum((v >> 7) << j for j, v in enumerate(g)))
        o.extend(v & 127 for v in g)
    return bytes(o)


def unpack7(q):
    o, i = bytearray(), 0
    while i < len(q):
        if len(q) - i < 2 or q[i] > 127: raise ValueError('bad packed data')
        k = min(7, len(q) - i - 1)
        for j in range(k): o.append(q[i + 1 + j] | (((q[i] >> j) & 1) << 7))
        i += 1 + k
    return bytes(o)


def w3(v): return bytes([v & 127, (v >> 7) & 127, (v >> 14) & 127])
def r3(b): return b[0] | b[1] << 7 | b[2] << 14
def tsum(b): return sum(b) & 0xFFFF

STATUS = {0: 'ok', 1: 'no such table', 2: 'not a good table (the keyboard\'s checks failed)', 3: 'out of order', 4: 'bad argument',
          6: 'the flash did not take it', 7: 'no room: run "compact" (or "wipe")', 8: 'no flash', 9: 'the area is damaged, or it holds the FM-1\'s sample slots (growing tables stop in front of one): "wipe --yes" erases EVERYTHING in the area, your tables as well ("get" what you want to keep first)'}


class Failed(Exception):
    pass


class Sim:
    def __init__(self, img, link):
        self.p = subprocess.Popen([link, img], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def ask(self, msg, timeout):
        self.p.stdin.write(' '.join('%02X' % v for v in msg) + '\n'); self.p.stdin.flush()
        line = self.p.stdout.readline()
        if not line or line.startswith('BAD'): raise Failed('the simulated keyboard refused the message')
        return bytes(int(t, 16) for t in line.split())


class Midi:
    def __init__(self, port):
        import mido
        self.mido = mido
        pick = lambda names: port if port in names else next((n for n in names if 'FM-1' in n or 'FM1' in n), None)
        o, i = pick(mido.get_output_names()), pick(mido.get_input_names())
        if not o or not i: raise Failed('no MIDI port with FM-1 in its name (is the keyboard on USB?)')
        self.out, self.inp = mido.open_output(o), mido.open_input(i)

    def ask(self, msg, timeout):
        for _ in self.inp.iter_pending(): pass
        self.out.send(self.mido.Message('sysex', data=list(msg[1:-1])))
        t = time.time()
        while time.time() - t < timeout:
            for m in self.inp.iter_pending():
                if m.type == 'sysex' and bytes(m.data[:3]) == b'\x7dWT': return bytes([0xF0]) + bytes(m.data) + b'\xF7'
            time.sleep(0.002)
        raise TimeoutError


class Keyboard:
    def __init__(self, tr): self.tr = tr; self.tries = 1; self.slots = 0

    def call(self, cmd, args=b'', timeout=5):
        msg = bytes([0xF0, 0x7D, 0x57, 0x54, cmd]) + args + b'\xF7'
        for attempt in range(3):
            self.tries = attempt + 1
            try: r = self.tr.ask(msg, timeout)
            except TimeoutError: continue
            if r[4] != cmd: raise Failed('the keyboard answered %02X to %02X' % (r[4], cmd))
            return r[5:-1]
        raise Failed('the keyboard did not answer')

    def ok(self, r):
        if r[0]: raise Failed(STATUS.get(r[0], 'status %d' % r[0]))
        return r[1:]

    def list(self):
        r = self.ok(self.call(0x10)); room, count, bm = r3(r[0:3]), r[3], r[4:9]
        ids = [i for i in range(32) if bm[i // 7] >> (i % 7) & 1]
        self.slots = r[9] if len(r) > 9 else 0
        info = {}
        for i in ids:
            t = self.ok(self.call(0x11, bytes([i])))
            info[i] = (bytes(t[7:18]).rstrip(b'\0').decode('ascii', 'replace'), r3(t[1:4]), r3(t[4:7]))
        return room, info

    def put(self, i, blob, progress=print):
        r = self.call(0x12, bytes([i]) + w3(len(blob)) + w3(tsum(blob)), 30)
        self.ok(r)
        n = max(1, min(r[1], CHUNK)) if len(r) > 1 else CHUNK
        seq = 0
        for off in range(0, len(blob), n):
            self.ok(self.call(0x13, bytes([seq]) + pack7(blob[off:off + n])))
            seq = (seq + 1) & 127
            progress('  %3d %%' % (100 * min(off + n, len(blob)) // len(blob)))
        r = self.call(0x14, timeout=10)
        if r[0] == 3 and self.tries > 1:                       # the first TEND's answer was lost and the retry found nothing open: is the table there?
            t = self.call(0x11, bytes([i]))
            if t[0] == 0 and r3(t[5:8]) == tsum(blob) and r3(t[2:5]) == len(blob): return
        self.ok(r)

    def get(self, i, size):
        out = bytearray()
        while len(out) < size:
            k = min(CHUNK, size - len(out))
            r = self.ok(self.call(0x16, bytes([i]) + w3(len(out)) + bytes([k])))
            out += unpack7(r[4:])
        return bytes(out)

    def delete(self, i):
        r = self.call(0x17, bytes([i]))
        if r[0] == 1 and self.tries > 1: return                # the first answer was lost and the delete had happened
        self.ok(r)
    def wipe(self): self.ok(self.call(0x18, b'UTAB', 120))


def main(argv):
    sim = link = port = None
    backup = None
    for opt in ('--sim', '--link', '--port', '--backup'):
        if opt in argv:
            i = argv.index(opt); v = argv[i + 1]; del argv[i:i + 2]
            if opt == '--sim': sim = v
            elif opt == '--link': link = v
            elif opt == '--port': port = v
            else: backup = v
    if len(argv) < 2: raise SystemExit(__doc__)
    kb = Keyboard(Sim(sim, link or 'build/wt_usx_link') if sim else Midi(port))
    cmd = argv[1]
    try:
        if cmd == 'list':
            room, info = kb.list()
            for i, (name, n, s) in sorted(info.items()): print('ID %2d  table %2d  %-11s %5d bytes' % (i, 32 + i, name, n))
            print('%d tables, room for %d more bytes' % (len(info), room))
            if kb.slots: print('WARNING: the area holds FM-1 sample slots (%s): a put is refused when it would erase one (the first put, or tables growing up to it); "wipe --yes" erases the whole area for good, your tables too; the room above counts the slots as free' % ', '.join(str(k + 1) for k in range(3) if kb.slots >> k & 1))
        elif cmd == 'put' and len(argv) == 4:
            blob = open(argv[3], 'rb').read(); kb.put(int(argv[2]), blob); print('table %d sent (%d bytes)' % (32 + int(argv[2]), len(blob)))
        elif cmd == 'get' and len(argv) == 4:
            room, info = kb.list(); i = int(argv[2])
            if i not in info: raise Failed('no table with ID %d' % i)
            open(argv[3], 'wb').write(kb.get(i, info[i][1])); print('read %d bytes' % info[i][1])
        elif cmd == 'delete' and len(argv) == 3: kb.delete(int(argv[2])); print('deleted')
        elif cmd == 'wipe':
            if '--yes' not in argv: raise SystemExit('wipe erases every user table: add --yes (use "compact" to keep them)')
            kb.wipe(); print('erased')
        elif cmd == 'compact':
            import os, tempfile, shutil
            room, info = kb.list(); keep = {i: kb.get(i, n) for i, (name, n, s) in info.items()}
            if not keep or kb.slots:                                # QA of rc25b: nothing of ours to keep, or sample slots here: compact would erase what is not ours
                if '--yes' not in argv: raise Failed('the area holds %s: compact would erase it. Use "wipe --yes" if that is what you want' % ('FM-1 sample slots' if kb.slots else 'no tables'))
            for i, b in keep.items():
                if tsum(b) != info[i][2]: raise Failed('table ID %d read back wrong; nothing was erased' % i)
            mine = backup is None
            backup = backup or tempfile.mkdtemp(prefix='wt_tables_')      # a copy on disk BEFORE the erase, always (QA of rc25)
            os.makedirs(backup, exist_ok=True)
            for i, b in keep.items(): open(os.path.join(backup, 'table_%02d.wtb' % i), 'wb').write(b)
            try:
                kb.wipe()
                for i, b in sorted(keep.items()):
                    for attempt in range(3):
                        try: kb.put(i, b, progress=lambda s: None); break
                        except Failed:
                            if attempt == 2: raise
                            time.sleep(1)
            except Failed as e:
                raise Failed('%s. Your tables are safe in %s: send them again with "put ID FILE" for each table_NN.wtb' % (e, backup))
            room2, _ = kb.list(); print('%d tables kept; room was %d bytes, now %d' % (len(keep), room, room2))
            if mine: shutil.rmtree(backup)
            else: print('copies kept in', backup)
        else: raise SystemExit(__doc__)
    except Failed as e:
        raise SystemExit('wt_send: %s' % e)


if __name__ == '__main__':
    main(sys.argv)
