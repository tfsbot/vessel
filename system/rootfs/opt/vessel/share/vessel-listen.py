#!/usr/bin/env python3
"""Vessel Listen: streams the "Vessel Listen (browser)" PipeWire output to web browsers.

Serves listen.html at / and the sound over a WebSocket at /ws, as 16-bit stereo PCM at
48 kHz in 20 ms pieces. It records (with pw-record) only while a browser is listening.
/touch says whether a Touch Panel module is serving its page on this Pi, so the Listen page
can show the touch controls too.
Python standard library only. Started by vessel-listen.
"""
import argparse
import asyncio
import base64
import hashlib
import json
import struct
import sys
import time

RATE, CHANNELS = 48000, 2
CHUNK_FRAMES = 960                       # 20 ms
CHUNK_BYTES = CHUNK_FRAMES * CHANNELS * 2
QUEUE_CHUNKS = 25                        # 0.5 s per browser; older sound is dropped
STOP_AFTER = 5.0                         # keep recording this long after the last browser leaves
WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

CAPTURE_CMD = [
    "pw-record", "--raw", "--rate", str(RATE), "--channels", str(CHANNELS), "--format", "s16",
    "--latency", "20ms", "--target", "vessel_listen",
    "-P", "{ stream.capture.sink = true node.name = vessel-listen-capture "
          "node.description = \"Vessel browser stream\" }",
    "-",
]


class TouchProbe:
    """Whether the Touch Panel page answers on this Pi (checked at most every 2 s)."""

    def __init__(self, port):
        self.port = port
        self.up = False
        self.checked = 0.0

    async def check(self):
        if not self.port:
            return False
        if time.monotonic() - self.checked < 2.0:
            return self.up
        self.checked = time.monotonic()
        up = False
        try:
            r, w = await asyncio.wait_for(asyncio.open_connection("127.0.0.1", self.port), 1.0)
            try:
                w.write(b"HEAD / HTTP/1.0\r\n\r\n")
                await w.drain()
                line = await asyncio.wait_for(r.readline(), 1.0)
                up = line.startswith(b"HTTP/1.") and b" 200" in line
            finally:
                w.close()
        except (OSError, asyncio.TimeoutError):
            up = False
        if up != self.up:
            log("Touch Panel page", "is up" if up else "is gone", "on port", self.port)
        self.up = up
        return up


def log(*a):
    print(time.strftime("%Y-%m-%d %H:%M:%S"), *a, flush=True)


def ws_frame(payload, opcode=2):
    n = len(payload)
    if n < 126:
        head = struct.pack("!BB", 0x80 | opcode, n)
    elif n < 65536:
        head = struct.pack("!BBH", 0x80 | opcode, 126, n)
    else:
        head = struct.pack("!BBQ", 0x80 | opcode, 127, n)
    return head + payload


def ws_accept(key):
    return base64.b64encode(hashlib.sha1((key + WS_GUID).encode()).digest()).decode()


class Hub:
    """Runs the recorder while anyone listens, and hands every piece to every browser."""

    def __init__(self, cmd):
        self.cmd = cmd
        self.clients = set()
        self.task = None
        self.stop_timer = None

    def add(self, q):
        self.clients.add(q)
        if self.stop_timer:
            self.stop_timer.cancel()
            self.stop_timer = None
        if not self.task or self.task.done():
            self.task = asyncio.ensure_future(self.capture())

    def remove(self, q):
        self.clients.discard(q)
        if not self.clients and self.task and not self.stop_timer:
            self.stop_timer = asyncio.get_running_loop().call_later(STOP_AFTER, self.stop)

    def stop(self):
        self.stop_timer = None
        if not self.clients and self.task:
            self.task.cancel()

    def send(self, msg):
        for q in list(self.clients):
            if q.full():
                q.get_nowait()
            q.put_nowait(msg)

    async def capture(self):
        try:
            await self._capture()
        finally:
            log("stopped recording")

    async def _capture(self):
        while self.clients:
            log("recording:", " ".join(self.cmd[:1]))
            try:
                proc = await asyncio.create_subprocess_exec(*self.cmd, stdout=asyncio.subprocess.PIPE)
            except OSError as e:
                log("can't start the recorder:", e)
                self.send(ws_frame(json.dumps({"error": "recorder missing"}).encode(), 1))
                await asyncio.sleep(5)
                continue
            try:
                while True:
                    data = await proc.stdout.readexactly(CHUNK_BYTES)
                    self.send(ws_frame(data))
            except asyncio.IncompleteReadError:
                log("the recorder stopped")
            finally:
                if proc.returncode is None:
                    proc.kill()
                await proc.wait()
            if self.clients:
                self.send(ws_frame(json.dumps({"error": "no sound source, retrying"}).encode(), 1))
                await asyncio.sleep(2)


async def read_ws(reader):
    """Read (and ignore) what the browser sends, until it closes."""
    while True:
        b0, b1 = await reader.readexactly(2)
        n = b1 & 0x7F
        if n == 126:
            n = struct.unpack("!H", await reader.readexactly(2))[0]
        elif n == 127:
            n = struct.unpack("!Q", await reader.readexactly(8))[0]
        if b1 & 0x80:
            await reader.readexactly(4)
        if n:
            await reader.readexactly(n)
        if b0 & 0x0F == 8:
            return


def make_handler(hub, page, touch):
    async def handle(reader, writer):
        try:
            head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 10)
            lines = head.decode("latin-1").split("\r\n")
            parts = lines[0].split(" ")
            path = parts[1].split("?")[0] if len(parts) > 1 else "/"
            headers = {}
            for line in lines[1:]:
                if ":" in line:
                    k, v = line.split(":", 1)
                    headers[k.strip().lower()] = v.strip()

            if path == "/ws" and headers.get("upgrade", "").lower() == "websocket":
                writer.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                              "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n"
                              % ws_accept(headers.get("sec-websocket-key", ""))).encode())
                info = {"rate": RATE, "channels": CHANNELS, "format": "s16le", "frames": CHUNK_FRAMES}
                writer.write(ws_frame(json.dumps(info).encode(), 1))
                await writer.drain()
                q = asyncio.Queue(maxsize=QUEUE_CHUNKS)
                peer = writer.get_extra_info("peername")
                log("listener joined:", peer[0] if peer else "?")
                hub.add(q)
                closed = asyncio.ensure_future(read_ws(reader))
                try:
                    while not closed.done():
                        get = asyncio.ensure_future(q.get())
                        done, _ = await asyncio.wait({get, closed}, return_when=asyncio.FIRST_COMPLETED)
                        if get in done:
                            writer.write(get.result())
                            await writer.drain()
                        else:
                            get.cancel()
                finally:
                    closed.cancel()
                    hub.remove(q)
                    log("listener left:", peer[0] if peer else "?")
            elif path == "/touch":
                body = json.dumps({"port": touch.port, "up": await touch.check()}).encode()
                writer.write(b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                             b"Cache-Control: no-store\r\nConnection: close\r\nContent-Length: "
                             + str(len(body)).encode() + b"\r\n\r\n" + body)
            elif path in ("/", "/index.html", "/listen"):
                with open(page, "rb") as f:
                    body = f.read()
                writer.write(b"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                             b"Cache-Control: no-store\r\nConnection: close\r\nContent-Length: "
                             + str(len(body)).encode() + b"\r\n\r\n" + body)
            else:
                writer.write(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
            await writer.drain()
        except (asyncio.IncompleteReadError, asyncio.LimitOverrunError, asyncio.TimeoutError,
                ConnectionError, OSError):
            pass
        finally:
            writer.close()
    return handle


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", type=int, default=9081)
    ap.add_argument("--page", default="/opt/vessel/share/listen.html")
    ap.add_argument("--touch-port", type=int, default=9080, help="the Touch Panel's port (0 = don't show touch controls)")
    ap.add_argument("--capture", help="command that writes raw s16le stereo 48 kHz to stdout (for testing)")
    a = ap.parse_args()
    cmd = a.capture.split() if a.capture else CAPTURE_CMD
    hub = Hub(cmd)
    loop = asyncio.new_event_loop()
    asyncio.set_event_loop(loop)
    server = loop.run_until_complete(asyncio.start_server(make_handler(hub, a.page, TouchProbe(a.touch_port)), port=a.port))
    log("listening on port", a.port)
    try:
        loop.run_until_complete(server.serve_forever())
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
