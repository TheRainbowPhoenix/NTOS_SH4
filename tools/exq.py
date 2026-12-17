#!/usr/bin/env python3
"""Drive Neptune on ExQlem (the EX-word QEMU machine): boot, screenshots, keys, taps.
  from exq import ExQ
  q = ExQ("build/exq.elf"); q.wait(8); q.shot("a.png"); q.type("ver\\n"); q.tap(100, 50); q.close()
Screenshots are turned the right way up (the machine shows the raw, 180-degree rotated panel)."""
import json, os, socket, struct, subprocess, time, tempfile

QEMU = os.environ.get("EXQ_QEMU", "/tmp/exq/bin/qemu-system-sh4eb")
W, H = 528, 320
KEY_MAILBOX = int(os.environ.get("EXQ_TEST_MAILBOX", "0xACFF0000"), 0)
CHAR_MAILBOX = KEY_MAILBOX + 0x100

class ExQ:
    def __init__(self, elf, extra=(), log=None):
        self.dir = tempfile.mkdtemp(prefix="exq")
        self.mon, self.qmp = self.dir + "/mon", self.dir + "/qmp"
        args = [QEMU, "-machine", "exword" + os.environ.get("EXQ_MACHINE_OPTS", ""), "-kernel", elf, "-display", "none", "-serial", "none",
                "-monitor", "unix:%s,server,nowait" % self.mon, "-gdb", "unix:%s,server,nowait" % (self.dir + "/gdb"), "-qmp", "unix:%s,server,nowait" % self.qmp,
                "-d", "guest_errors,unimp", "-D", log or self.dir + "/qemu.log"] + list(extra)
        self.p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=open(self.dir + "/stderr.txt", "wb"))
        for _ in range(100):
            if os.path.exists(self.qmp) and os.path.exists(self.mon): break
            time.sleep(0.05)
        self.m = socket.socket(socket.AF_UNIX); self.m.connect(self.mon); time.sleep(0.3); self.m.recv(65536)
        self.q = socket.socket(socket.AF_UNIX); self.q.connect(self.qmp); self.q.recv(65536)
        self.qcmd({"execute": "qmp_capabilities"})
        self.t0 = time.time()

    # ---- keys: the matrix image the keypad driver reads from hal/sh/io.c's test mailbox (EXQ_KEYS) ----
    LETTERS = {"q": (3,1), "w": (3,2), "e": (4,1), "r": (5,1), "t": (5,2), "y": (7,4), "u": (6,1), "i": (6,2), "o": (7,1), "p": (8,1),
               "a": (3,3), "s": (4,2), "d": (4,3), "f": (5,3), "g": (7,5), "h": (6,5), "j": (6,3), "k": (7,2), "l": (8,2),
               "z": (3,5), "x": (4,4), "c": (5,4), "v": (5,7), "b": (5,7), "n": (6,4), "m": (7,3)}
    LETTERS["v"] = (5,5); LETTERS["b"] = (5,7)
    NAMED = {"\n": (6,6), "enter": (6,6), "del": (8,4), "bs": (8,4), "esc": (5,6), "exit": (5,6), " ": (4,5), "tab": (8,6),
             "up": (7,6), "down": (6,7), "left": (7,7), "right": (8,7), "pgup": (3,7), "pgdn": (4,7),
             "f1": (1,1), "f2": (1,2), "f3": (1,3), "f4": (1,4), "f5": (1,5), "f6": (1,6), "f7": (1,7), "f10": (2,1),
             "audio": (8,5), "layout": (4,6)}
    SHIFT, ALPHA = (3,4), (8,3)
    DIGITS = "1234567890"
    def _gdb(self):
        if getattr(self, "g", None): return self.g
        g = socket.socket(socket.AF_UNIX)
        for _ in range(50):
            try: g.connect(self.dir + "/gdb"); break
            except OSError: time.sleep(0.1)
        self.g = g; self.running = False; return g
    def _recv_packet(self):
        buf = b""; self.g.settimeout(3)
        while True:
            m = [i for i, c in enumerate(buf) if c == 0x24]
            if m and b"#" in buf[m[0]:] and len(buf) >= buf.index(b"#", m[0]) + 3: break
            d = self.g.recv(65536)
            if not d: break
            buf += d
        self.g.send(b"+"); return buf
    def _send(self, body):
        self.g.send(("$%s#%02x" % (body, sum(body.encode()) & 255)).encode())
    def _stop(self):
        if self.running:
            self.g.send(b"\x03"); self._recv_packet(); self.running = False
    def _go(self):
        self._send("c"); self.running = True
    def _rsp(self, body):
        self._gdb(); self._stop(); self._send(body); r = self._recv_packet(); self._go(); return r
    def write_mem(self, addr, data):
        return b"OK" in self._rsp("M%x,%x:%s" % (addr, len(data), data.hex()))
    def read_mem(self, addr, n):
        r = self._rsp("m%x,%x" % (addr, n))
        body = r.split(b"$")[-1].split(b"#")[0]; return bytes.fromhex(body.decode())
    def matrix(self, keys):
        words = [0] * 6
        for (row, col) in keys: words[row >> 1] |= 1 << ((row & 1) * 8 + col)
        a = words[0] | words[1] << 16; b = words[2] | words[3] << 16; c = words[4] | words[5] << 16
        img = struct.pack(">IIIIII", 0x45585131, 0xBA7A7ECE, a, b, c, a ^ b ^ c ^ 0x5A5A5A5A) if keys else bytes(24)
        # the SH is big-endian and the gdb stub writes bytes in guest order, so this is already the guest's layout
        self.write_mem(KEY_MAILBOX, img)
    def press(self, *keys, hold=0.12, gap=0.12):
        self.matrix(list(keys)); time.sleep(hold); self.matrix([]); time.sleep(gap)
    def type(self, text, hold=0.12, gap=0.1):
        sh = {"!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8", "(": "9", ")": "0"}
        for ch in text:
            if ch == "\n": self.press(self.NAMED["\n"], hold=hold, gap=gap)
            elif ch == " ": self.press(self.NAMED[" "], hold=hold, gap=gap)
            elif ch.isalpha():
                k = self.LETTERS[ch.lower()]
                self.press(k, self.SHIFT, hold=hold, gap=gap) if ch.isupper() else self.press(k, hold=hold, gap=gap)
            elif ch.isdigit():
                i = self.DIGITS.index(ch); self.press(self.LETTERS["qwertyuiop"[i]], self.ALPHA, hold=hold, gap=gap)
            elif ch == ".": self.press(self.LETTERS["a"], self.ALPHA, hold=hold, gap=gap)
            elif ch == ":": self.press(self.LETTERS["a"], self.ALPHA, self.SHIFT, hold=hold, gap=gap)
            elif ch in sh: self.press(self.LETTERS["qwertyuiop"[self.DIGITS.index(sh[ch])]], self.ALPHA, self.SHIFT, hold=hold, gap=gap)
    def send(self, text, chunk=24):
        """queue characters straight into the input queue (drivers/keypad.c exq_chars): any ASCII, quick"""
        data = text.encode("latin-1"); i = 0
        while i < len(data):
            q = self.read_mem(CHAR_MAILBOX, 16); head, tail = struct.unpack(">II", q[8:16])
            if q[:8] != struct.pack(">II", 0x45585132, 0xC4A25EED): head = tail = 0
            free = 128 - (head - tail)
            n = min(chunk, free, len(data) - i)
            if n <= 0: time.sleep(0.2); continue
            first = min(n, 128 - (head & 127))
            self.write_mem((CHAR_MAILBOX + 16) + (head & 127), data[i:i + first])
            if n > first: self.write_mem((CHAR_MAILBOX + 16), data[i + first:i + n])
            self.write_mem(CHAR_MAILBOX, struct.pack(">IIII", 0x45585132, 0xC4A25EED, head + n, tail) if q[:8] != struct.pack(">II", 0x45585132, 0xC4A25EED) else struct.pack(">II", 0x45585132, 0xC4A25EED) + struct.pack(">I", head + n))
            i += n; time.sleep(0.15)
    def line(self, text, wait=0.5):
        self.send(text + "\n"); time.sleep(wait)
    def named(self, name, **kw): self.press(self.NAMED[name], **kw)

    def qcmd(self, c):
        self.q.send((json.dumps(c) + "\n").encode()); time.sleep(0.02)
        return self.q.recv(65536)
    def hmp(self, line, wait=0.1):
        self.m.send((line + "\n").encode()); time.sleep(wait)
        try: self.m.settimeout(0.2); return self.m.recv(65536)
        except Exception: return b""
    def wait(self, s): time.sleep(s)
    def shot(self, path="shot.png", rotate=True):
        raw = self.dir + "/s.ppm"
        self.hmp("screendump " + raw, 0.6)
        from PIL import Image
        im = Image.open(raw)
        if rotate: im = im.rotate(180)
        im.save(path); return path
    def touch(self, x, y, down):
        # x, y in panel pixels as shown by shot(): the absolute axis spans the raw (rotated) panel
        rx, ry = W - 1 - x, H - 1 - y
        ev = [{"type": "abs", "data": {"axis": "x", "value": int(rx * 32767 / (W - 1))}},
              {"type": "abs", "data": {"axis": "y", "value": int(ry * 32767 / (H - 1))}},
              {"type": "btn", "data": {"down": down, "button": "left"}}]
        self.qcmd({"execute": "input-send-event", "arguments": {"events": ev}})
    def tap(self, x, y, hold=0.25):
        self.touch(x, y, True); time.sleep(hold); self.touch(x, y, False); time.sleep(0.25)
    def drag(self, x0, y0, x1, y1, steps=8, hold=0.05):
        self.touch(x0, y0, True)
        for i in range(1, steps + 1):
            time.sleep(hold); self.touch(x0 + (x1 - x0) * i // steps, y0 + (y1 - y0) * i // steps, True)
        self.touch(x1, y1, False); time.sleep(0.25)
    def mem(self, addr, n):
        out = self.dir + "/m.bin"
        self.hmp("pmemsave 0x%x %d %s" % (addr, n, out), 0.5)
        return open(out, "rb").read()
    def close(self):
        try: self.hmp("quit", 0.1)
        except Exception: pass
        self.p.terminate()
