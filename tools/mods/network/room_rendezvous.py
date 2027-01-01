"""Short-lived TCP rendezvous for player-selected VK rooms, no outbound sockets."""
import argparse
import asyncio
import ipaddress
import re
import time

PORT = 47462
HELLO = re.compile(rb"P4R1 ([HJ]) ([0-9a-f]{32})\n")
LENGTH = 40
MAX_BUFFER = 128 * 1024


class Hub:
    def __init__(self, networks, clock=time.monotonic):
        self.networks = networks
        self.clock = clock
        self.live = set()
        self.waiting = {}
        self.accepted = 0
        self.next_window = clock()+1

    def admit(self, link, address):
        if len(self.live) >= 128:
            return False
        ip = ipaddress.IPv4Address(address)
        if not any(ip in net for net in self.networks):
            return False
        now = self.clock()
        if now >= self.next_window:
            self.accepted = 0
            self.next_window = now+1
        if self.accepted >= 64 or sum(p.address == address for p in self.live) >= 24:
            return False
        self.accepted += 1
        link.address = address
        self.live.add(link)
        return True

    def register(self, link, side, tag):
        link.side, link.tag = side, tag
        queues = self.waiting.setdefault(tag, {b'H': [], b'J': []})
        other = queues[b'J' if side == b'H' else b'H']
        if not other:
            # A single standby per room. Bound the burst of unpaired joiners.
            if len(queues[side]) >= (1 if side == b'H' else 10):
                link.close()
                return
            queues[side].append(link)
            if side == b'H':
                link.waiting_ack()
            else:
                link.deadline = self.clock()+4
            return
        peer = other.pop(0)
        if not any(queues.values()):
            del self.waiting[tag]
        peer.peer, link.peer = link, peer
        for p in (peer, link):
            p.deadline = self.clock()+10
            p.transport.write(b'G')

    def forget(self, link):
        self.live.discard(link)
        q = self.waiting.get(link.tag)
        if q and link in q[link.side]:
            q[link.side].remove(link)
            if not any(q.values()):
                del self.waiting[link.tag]

    def tick(self):
        now = self.clock()
        for link in list(self.live):
            if link.closed:
                continue
            if now >= link.deadline:
                link.close()
            elif not link.peer and link.side == b'H' and now >= link.beacon:
                link.waiting_ack()


class Link(asyncio.Protocol):
    def __init__(self, hub):
        self.hub = hub
        self.header = bytearray()
        self.side = self.tag = self.peer = None
        self.closed = self.begun = False
        self.credit = MAX_BUFFER

    def connection_made(self, transport):
        self.transport = transport
        self.last = self.hub.clock()
        self.deadline = self.last+3
        if not self.hub.admit(self, transport.get_extra_info('peername')[0]):
            self.close()

    def close(self):
        if self.closed:
            return
        self.closed = True
        self.hub.forget(self)
        other, self.peer = self.peer, None
        self.transport.abort()
        if other:
            other.close()

    def connection_lost(self, exc):
        self.close()

    def waiting_ack(self):
        if self.transport.get_write_buffer_size() >= 128:
            self.close()
            return
        self.transport.write(b'W')
        self.beacon = self.hub.clock()+2
        self.deadline = self.hub.clock()+120

    def data_received(self, data):
        if self.closed or not data:
            return
        if self.peer is None:
            # No optimistic TLS or trailing bytes before pairing.
            if self.side or len(self.header)+len(data) > LENGTH:
                self.close()
                return
            self.header.extend(data)
            if len(self.header) == LENGTH:
                match = HELLO.fullmatch(self.header)
                if not match:
                    self.close()
                    return
                self.hub.register(self, *match.groups())
            return
        # Only a TLS handshake may start a stream. TLS authentication is
        # exclusively the clients' job, never infer trust from this byte.
        if not self.begun and data[0] != 22:
            self.close()
            return
        self.begun = True
        now = self.hub.clock()
        self.credit = min(MAX_BUFFER, self.credit+(now-self.last)*65536)-len(data)
        self.last = now
        self.deadline = now+12
        sink = self.peer.transport
        if self.credit < 0 or sink.get_write_buffer_size()+len(data) > MAX_BUFFER:
            self.close()
            return
        sink.write(data)


def options(args=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind",type=ipaddress.IPv4Address,default="127.0.0.1")
    parser.add_argument("--allow-remote",action="store_true")
    parser.add_argument("--allow",type=ipaddress.IPv4Network,action="append",default=[],metavar="CLIENT-CIDR")
    opts = parser.parse_args(args)
    if opts.bind.is_multicast or opts.bind.is_reserved:
        parser.error("invalid bind interface")
    if not opts.bind.is_loopback and not (opts.allow_remote and opts.allow):
        parser.error("non-local binding requires --allow-remote and explicit --allow CIDR")
    if (opts.allow and not opts.allow_remote) or any(net.prefixlen == 0 for net in opts.allow):
        parser.error("use explicit client network ranges and --allow-remote")
    return opts


async def serve(opts):
    loop = asyncio.get_running_loop()
    hub = Hub([ipaddress.IPv4Network("127.0.0.1/32"), *opts.allow])
    server = await loop.create_server(lambda: Link(hub), str(opts.bind), PORT, backlog=64)
    print("P4R1 relay ready; TCP", PORT, flush=True)
    async with server:
        try:
            while True:
                await asyncio.sleep(.25)
                hub.tick()
        finally:
            for link in list(hub.live):
                link.close()


if __name__=="__main__":
    try:
        asyncio.run(serve(options()))
    except KeyboardInterrupt:
        pass
