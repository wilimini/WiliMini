"""Host tests for the LocationFree base station: python3 -m unittest test_lf

FakePSP follows the 6.61 player and middleware as read from the firmware (client A,
0x3a1e0; discovery 0x3ca88). Passing these tests shows the server matches that
reading; it does not show a real PSP accepts it.
"""

import hashlib
import os
import random
import socket
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lfproto as lp  # noqa: E402
import lf_server  # noqa: E402

lf_server.log = lambda *a: None


class FakePSP:
    def __init__(self, mac=bytes.fromhex('0016fe123456'), discovery_port=lp.DISCOVERY_PORT):
        self.identity = lp.identity_from_mac(mac)
        self.discovery_port = discovery_port

    def discover(self, target='127.0.0.1', mode=1, timeout=1.0):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        s.settimeout(timeout)
        s.sendto(lp.build_search(mode), (target, self.discovery_port))
        found = []
        try:
            while True:
                data, peer = s.recvfrom(2048)
                r = lp.psp_parse_notify(data, peer[0])
                if r:
                    found.append(r)
        except socket.timeout:
            pass
        s.close()
        return found

    def _recv_headers(self, f):
        status = f.readline().decode('latin-1').split(None, 2)
        hdrs = {}
        while True:
            h = f.readline()
            if h in (b'\r\n', b'\n', b''):
                break
            k, _, v = h.decode('latin-1').partition(':')
            hdrs[k.strip().lower()] = v.strip()
        return int(status[1]), status[2].strip() if len(status) > 2 else '', hdrs

    def register(self, host, port, password, user, alias='Primary Monitor', uri_ok=True):
        """Client A. Returns (code, stored reply fields)."""
        sock = socket.create_connection((host, port), timeout=5)
        f = sock.makefile('rb')
        common = (f'Host: {host}:{port}\r\nUser-Agent: LFXStreamingClient\r\n'
                  'Proxy-Connection: Keep-Alive\r\nConnection: Keep-Alive\r\n')
        tail = 'Pragma: no-cache\r\nCache-control: no-cache, no-store\r\n'
        sock.sendall(f'GET {lp.REG_PATH} HTTP/1.1\r\n{common}{tail}\r\n'.encode())
        st, reason, hdrs = self._recv_headers(f)  # the PSP does not read a 401 body
        if st != 401:
            sock.close()
            return (('503', reason) if st == 503 else ('status', st)), None
        ch = lp.psp_parse_challenge(hdrs.get('www-authenticate', ''))
        if not ch['nonce']:
            sock.close()
            return ('no nonce',), None
        nc = '%08d' % 1
        cnonce = hashlib.md5(b'%d%d' % (random.random() * 1e9, random.random() * 1e9)).hexdigest()
        resp = lp.digest_response(user, ch['realm'], password, ch['nonce'], nc, cnonce,
                                  ch['qop'], lp.REG_PATH, 'GET')
        auth = (f'Digest username="{user}", realm="{ch["realm"]}", uri="{lp.REG_PATH}", '
                f'algorithm=MD5, nonce="{ch["nonce"]}", cnonce="{cnonce}", '
                f'qop="{ch["qop"]}", nc={nc}, response="{resp}"')
        body = lp.psp_encrypt(lp.build_request_plaintext(self.identity, alias), password)
        sock.sendall((f'POST {lp.REG_PATH} HTTP/1.1\r\n{common}Authorization: {auth}\r\n{tail}'
                      'Transfer-Encoding: chunked\r\n\r\n').encode())
        sock.sendall(b'%x\r\n' % len(body) + body + b'\r\n' + b'0\r\n\r\n')
        st, reason, hdrs = self._recv_headers(f)
        if st != 200:
            sock.close()
            return ('status', st), None
        if 'chunked' in hdrs.get('transfer-encoding', ''):
            raise AssertionError('test PSP expects Content-Length from this server')
        n = int(hdrs['content-length'])
        data = f.read(n)
        sock.close()
        if not data.startswith(b'Registration OK'):
            return ('NG', data.decode('latin-1').strip()), None
        cut = min(i for i in (data.find(b'\r'), data.find(b'\n')) if i >= 0)
        rest = data[cut + 2:] if data[cut:cut + 2] == b'\r\n' else data[cut + 1:]
        if n <= len('Registration OK\n'):
            return ('OK',), {}
        # The PSP decrypts ceil(total / 16) blocks from here: past the end of what was
        # sent, into whatever is in its buffer. Model that with random bytes.
        rest += os.urandom(n)
        code, fields = lp.psp_parse_reply(lp.psp_decrypt(rest, n, password))
        return ('OK' if code == 0 else 'bad reply',), fields


class Crypto(unittest.TestCase):
    def test_aes_key(self):
        self.assertEqual(lp.aes_key('1234'), b'1234\x00Location Fr')
        self.assertEqual(lp.aes_key('0123456789abcdefXYZ'), b'0123456789abcdef')

    def test_easy_password(self):
        # Value from the first prototype of 0x367e4.
        self.assertEqual(lp.easy_password('12345678'), 'af7299a2214c7b031b6572dcd5d3d6f7')

    def test_body_round_trip_all_lengths(self):
        for n in range(0, 70):
            plain = bytes(random.randrange(1, 256) for _ in range(n))
            c = lp.psp_encrypt(plain, 'pw')
            self.assertEqual(len(c), (n + 16) // 16 * 16)
            self.assertEqual(lp.server_decrypt_request(c, 'pw'), plain.split(b'\0')[0])

    def test_challenge_parser_skips_cnonce(self):
        ch = lp.psp_parse_challenge('Digest cnonce="aa", nonce="bb", realm=R, qop="auth"')
        self.assertEqual((ch['nonce'], ch['realm'], ch['qop']), ('bb', 'R', 'auth'))

    def test_identity(self):
        i = lp.identity_from_mac(bytes.fromhex('0016fe123456'))
        self.assertEqual(i['ETHER_MAC_ADDR_P'], '0016FE123456')
        self.assertEqual(len(i['LFX_SHRD_KEY_1']), 128)
        self.assertEqual(i['LFX_SHRD_KEY_1'][:32].lower(),
                         hashlib.md5(b'0016FE123456saito').hexdigest())


class Erd(unittest.TestCase):
    def test_round_trip(self):
        blob = lp.make_erd('192.168.1.10', 7778, '12345678', 'LFSERVER-JP')
        self.assertEqual(blob[:4], lp.ERD_MAGIC)
        self.assertEqual((len(blob) - 4) % 16, 0)
        self.assertEqual(lp.psp_read_erd(blob),
                         {'DOMAIN': '192.168.1.10', 'PORT': 7778, 'PASSWORD': '12345678',
                          'MODEL': 'LFSERVER-JP', 'SOFTVER': '1.000', 'ID': 'WILIMINI0001'})

    def test_tamper_detected(self):
        blob = bytearray(lp.make_erd('h', 1, 'c', 'X-US'))
        blob[-20] ^= 1
        with self.assertRaises(ValueError):
            lp.psp_read_erd(bytes(blob))

    def test_region_required(self):
        with self.assertRaises(ValueError):
            lp.make_erd('h', 1, 'c', 'NOREGION')


class Server(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = lf_server.Store(os.path.join(self.tmp.name, 'reg.json'))
        self.servers = []

    def tearDown(self):
        for s in self.servers:
            s.shutdown()
            s.server_close()
        self.tmp.cleanup()

    def start(self, **kw):
        kw.setdefault('netav_port', 0)
        kw.setdefault('host', '127.0.0.1')
        bs = lf_server.BaseStation(store=self.store, **kw)
        self.servers += lf_server.start(bs, '127.0.0.1', 0)
        return bs, self.servers[-2].server_address[1]

    def test_easy_registration(self):
        bs, dport = self.start(mode='REGISTRATION')
        psp = FakePSP(discovery_port=dport)
        found = psp.discover()
        self.assertEqual(len(found), 1)
        b = found[0]
        self.assertEqual((b['mode'], b['port']), (1, bs.netav_port))
        self.assertNotEqual(b['region'], 0)
        # Easy flow: host = NOTIFY sender IP, port = NetAV_Port, code = Nonce (doc 4.6).
        res, fields = psp.register(b['sender_ip'], b['port'], lp.easy_password(b['nonce']),
                                   lp.USER_EASY)
        self.assertEqual(res, ('OK',))
        self.assertEqual(fields['ETHER_MAC_ADDR_B'], bs.mac_b)
        self.assertEqual(fields['ALIAS'], 'Primary Monitor')
        rec = self.store.load()['0016FE123456']
        self.assertEqual(rec['LFX_SHRD_KEY_1'], psp.identity['LFX_SHRD_KEY_1'])
        cred = lp.streaming_credentials(rec)
        self.assertEqual(cred['username'], '0016FE123456')
        self.assertEqual(os.stat(self.store.path).st_mode & 0o777, 0o600)

    def test_wrong_nonce_rejected(self):
        bs, _ = self.start(mode='REGISTRATION')
        res, _ = FakePSP().register('127.0.0.1', bs.netav_port, lp.easy_password('nope'),
                                    lp.USER_EASY)
        self.assertEqual(res, ('status', 401))

    def test_easy_closed_in_normal_mode(self):
        bs, _ = self.start(mode='NORMAL', code='4321')
        res, _ = FakePSP().register('127.0.0.1', bs.netav_port,
                                    lp.easy_password(bs.nonce), lp.USER_EASY)
        self.assertEqual(res, ('status', 401))

    def test_disabled_gives_503(self):
        bs, _ = self.start(mode='NORMAL')
        res, _ = FakePSP().register('127.0.0.1', bs.netav_port, 'x', lp.USER_NORMAL)
        self.assertEqual(res, ('503', 'Service Unavailable (disabled)'))

    def test_normal_registration_from_erd(self):
        bs, _ = self.start(mode='NORMAL', code='12345678')
        erd = lp.psp_read_erd(lp.make_erd('127.0.0.1', bs.netav_port, '12345678',
                                          'LFSERVER-JP'))
        self.assertNotEqual(lp.region_of(erd['MODEL']), 0)
        res, fields = FakePSP().register(erd['DOMAIN'], erd['PORT'], erd['PASSWORD'],
                                         lp.USER_NORMAL, alias='Living room')
        self.assertEqual(res, ('OK',))
        self.assertEqual(fields['ALIAS'], 'Living room')

    def test_normal_wrong_code(self):
        bs, _ = self.start(mode='NORMAL', code='12345678')
        res, _ = FakePSP().register('127.0.0.1', bs.netav_port, '00000000', lp.USER_NORMAL)
        self.assertEqual(res, ('status', 401))

    def test_max_monitors(self):
        bs, _ = self.start(mode='REGISTRATION', max_monitors=1)
        pw = lp.easy_password(bs.nonce)
        self.assertEqual(FakePSP(bytes(6)).register('127.0.0.1', bs.netav_port, pw,
                                                    lp.USER_EASY)[0], ('OK',))
        res, _ = FakePSP(bytes(5) + b'\1').register('127.0.0.1', bs.netav_port, pw,
                                                    lp.USER_EASY)
        self.assertEqual(res, ('NG', 'Registration NG: exceeds maximum monitors'))


if __name__ == '__main__':
    unittest.main()
