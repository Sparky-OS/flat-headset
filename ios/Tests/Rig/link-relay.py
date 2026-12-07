#!/usr/bin/env python3
"""link-relay.py LISTEN_PORT TARGET_PORT SPEC LOG: a shaped link between the rig's receiver and KRdp, inside the row's own
network namespace (127.0.0.1 only), in user space: the kernel's queueing disciplines (netem, tbf) are modules the station
need not have loaded, and loading one from a container changes the computer's kernel.

SPEC is comma-separated key=value, each direction shaped alike and on its own:
  rate=BITS     the link's rate in bits a second (k, M suffixes allowed); bytes leave at that rate, in order
  delay=MS      one-way delay added after a byte left the link
  jitter=MS     a uniform extra delay of 0..MS per chunk, never reordering (a later chunk never overtakes)
  loss=P        per 1500-byte packet, the probability that it is lost; TCP then sends it again, so the relay stalls that
                direction by one round trip (2 x delay + 2 ms) at that packet: a lost packet costs time, never data
  queue=BYTES   the bottleneck's buffer; past it the relay stops reading, so the sender's own socket fills (default 256k)
  change=S:SPEC after S seconds from the first connection, the keys of SPEC (joined with ';') replace the current ones
Every second the log gets one line per direction: bytes delivered, the rate delivered, the queue, the stalls."""
import asyncio, random, sys, time

def parse(spec):
    out = {}
    for item in filter(None, spec.split(",")):
        k, v = item.split("=", 1)
        if k == "change":
            s, rest = v.split(":", 1); out["change"] = (float(s), parse(rest.replace(";", ",")))
            continue
        mult = 1
        if k == "rate" and v[-1] in "kKmMgG":
            mult = {"k": 1e3, "m": 1e6, "g": 1e9}[v[-1].lower()]; v = v[:-1]
        out[k] = float(v) * mult
    return out

class Direction:
    def __init__(self, name, link):
        self.name, self.link = name, link
        self.free = 0.0          # when the link has sent everything queued (monotonic seconds)
        self.last = 0.0          # the last delivery time, so jitter never reorders
        self.delivered = 0; self.stalls = 0; self.queued = 0

    async def run(self, reader, writer, log):
        q = asyncio.Queue()
        async def deliver():
            while True:
                at, data = await q.get()
                if data is None:
                    break
                wait = at - time.monotonic()
                if wait > 0:
                    await asyncio.sleep(wait)
                writer.write(data); await writer.drain()
                self.delivered += len(data); self.queued -= len(data)
            writer.close()
        task = asyncio.create_task(deliver())
        while True:
            data = await reader.read(65536)
            if not data:
                break
            p = self.link.p
            now = time.monotonic()
            while (self.free - now) * p.get("rate", 1e12) / 8 > p.get("queue", 262144):
                await asyncio.sleep(0.001); now = time.monotonic()
            for i in range(0, len(data), 1500):
                part = data[i:i + 1500]
                start = max(now, self.free)
                if random.random() < p.get("loss", 0):
                    start += (2 * p.get("delay", 0) + 2) / 1000; self.stalls += 1
                self.free = start + len(part) * 8 / p.get("rate", 1e12)
            at = self.free + p.get("delay", 0) / 1000 + random.uniform(0, p.get("jitter", 0)) / 1000
            at = max(at, self.last); self.last = at
            self.queued += len(data)
            await q.put((at, data))
        await q.put((0, None)); await task

class Link:
    def __init__(self, spec, log):
        self.p = parse(spec); self.log = log; self.t0 = None
        self.dirs = []

    async def reporter(self):
        prev = {}
        while True:
            await asyncio.sleep(1)
            if self.t0 is None:
                continue
            t = time.monotonic() - self.t0
            if "change" in self.p and t >= self.p["change"][0]:
                new = dict(self.p); new.pop("change"); new.update(self.p["change"][1]); self.p = new
                self.log.write(f"{t:8.1f} change {self.p}\n")
            for d in self.dirs:
                b = d.delivered - prev.get(d, 0); prev[d] = d.delivered
                self.log.write(f"{t:8.1f} {d.name} delivered {d.delivered} rate {b * 8 / 1e6:.2f} Mbit/s queued {d.queued} stalls {d.stalls} mono {time.monotonic():.3f}\n")
            self.log.flush()

async def main():
    listen, target, spec, logpath = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3], sys.argv[4]
    log = open(logpath, "a", buffering=1)
    link = Link(spec, log)
    log.write(f"link {link.p} listen {listen} target {target}\n")
    async def handle(cr, cw):
        if link.t0 is None:
            link.t0 = time.monotonic()
        sr, sw = await asyncio.open_connection("127.0.0.1", target)
        up, down = Direction("to-server", link), Direction("to-receiver", link)
        link.dirs += [up, down]
        await asyncio.gather(up.run(cr, sw, log), down.run(sr, cw, log), return_exceptions=True)
    server = await asyncio.start_server(handle, "127.0.0.1", listen)
    asyncio.create_task(link.reporter())
    async with server:
        await server.serve_forever()

asyncio.run(main())
