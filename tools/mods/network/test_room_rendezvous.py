"""In-memory protocol tests. No socket creation, external addresses or game."""
import contextlib
import io
import ipaddress
import unittest
import room_rendezvous as broker


class Transport:
    def __init__(self, ip):
        self.ip=ip
        self.aborted=False
        self.sent=[]
        self.backlog=0

    def write(self, data):
        assert not self.aborted
        self.sent.append(bytes(data))

    def get_extra_info(self, key):
        assert key=='peername'
        return (self.ip,12345)

    def get_write_buffer_size(self):
        return self.backlog

    def abort(self):
        self.aborted=True


class Matching(unittest.TestCase):
    def setUp(self):
        self.now=10
        self.hub=broker.Hub([ipaddress.IPv4Network('127.0.0.1/32')],lambda:self.now)

    def open(self, ip="127.0.0.1"):
        link=broker.Link(self.hub)
        link.connection_made(Transport(ip))
        return link

    def join(self,role,tag=b'a'):
        link=self.open()
        hello=b'P4R1 '+role+b' '+tag*32+b'\n'
        self.assertEqual(len(hello),broker.LENGTH)
        for x in hello:link.data_received(bytes([x]))
        return link

    def test_matching(self):
        a=self.join(b'H');b=self.join(b'J',b'b')
        self.assertEqual(a.transport.sent,[b'W'])
        self.assertFalse(b.transport.sent)
        self.now+=2;self.hub.tick()
        self.assertEqual(a.transport.sent,[b'W',b'W'])
        self.assertTrue(self.join(b'H').closed)
        c=self.join(b'J');d=self.join(b'H',b'b')
        self.assertIs(a.peer,c)
        self.assertIs(b.peer,d)
        self.assertEqual(a.transport.sent[-1],b'G')
        self.assertEqual(c.transport.sent,[b'G'])
        c.data_received(b'\x16');a.data_received(b'\x16abc');c.data_received(b'xyz')
        self.assertEqual(a.transport.sent[-2:],[b'\x16',b'xyz'])
        self.assertEqual(c.transport.sent[-1],b'\x16abc')
        self.assertEqual(d.transport.sent,[b'G'])
        a.connection_lost(None)
        self.assertTrue(c.closed)
        self.assertFalse(b.closed or d.closed)
        b.transport.backlog=broker.MAX_BUFFER
        d.data_received(b'\x16')
        self.assertFalse(self.hub.live or self.hub.waiting)

    def test_timeouts_and_quotas(self):
        a=self.open()
        clients=[self.join(b'J') for i in range(11)]
        self.assertTrue(clients[-1].closed)
        self.now+=5;self.hub.tick()
        self.assertTrue(a.closed and all(x.closed for x in clients))
        self.assertFalse(self.hub.waiting)
        host=self.join(b'H');guest=self.join(b'J')
        guest.data_received(b'\x16'+b'x'*broker.MAX_BUFFER)
        self.assertTrue(host.closed and guest.closed)
        self.assertTrue(self.open("192.168.0.7").closed)
        links=[self.open() for i in range(25)]
        self.assertTrue(links[-1].closed)
        self.assertEqual(len(self.hub.live),24)

    def test_closed_protocol(self):
        for data in (b'?'*40,b'P4R1 H '+b'a'*32+b'\n!',b'a'*1000):
            c=self.open(); c.data_received(data)
            self.assertTrue(c.closed)
        a=self.join(b'H');b=self.join(b'J')
        b.data_received(b'plaintext')
        self.assertTrue(a.closed and b.closed)
        a=self.join(b'H')
        a.data_received(b'\x16')
        self.assertFalse(self.hub.waiting)
        a=self.join(b'H');b=self.join(b'J')
        self.now+=11;self.hub.tick()
        self.assertTrue(a.closed and b.closed)

    def test_operator(self):
        self.assertTrue(broker.options([]).bind.is_loopback)
        for args in (['--bind','0.0.0.0'],['--bind','0.0.0.0','--allow-remote'],
                     ['--allow-remote','--allow','0.0.0.0/0']):
            with contextlib.redirect_stderr(io.StringIO()),self.assertRaises(SystemExit):
                broker.options(args)
        config=broker.options(['--bind','0.0.0.0','--allow-remote','--allow','192.168.0.7/32'])
        self.assertEqual(len(config.allow),1)


if __name__=='__main__':
    unittest.main()
