#!/usr/bin/env python3
"""A LocationFree base station for the PSP's LocationFree Player (firmware 6.61).

It answers discovery on UDP 7777 and registration (/lfx/registration) on the NetAV port,
following docs/locationfree-protocol-661.md sections 3 and 4. Streaming (section 5) is
not served yet. Built from static analysis only: not yet tried with a real PSP.

  lf_server.py serve [--mode registration] [--code 1234] ...
  lf_server.py make-erd --domain 192.168.1.10 --port 7778 --code 1234 -o REGISTME.ERD
  lf_server.py easy-password NONCE
"""

import argparse
import hashlib
import json
import os
import secrets
import socket
import socketserver
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lfproto as lp  # noqa: E402

DEFAULT_STORE = os.path.join(os.environ.get('XDG_STATE_HOME') or
                             os.path.expanduser('~/.local/state'),
                             'wilimini-locationfree', 'registrations.json')


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, file=sys.stderr, flush=True)


def local_ip_towards(addr):
    """The address of this host on the route to addr."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect((addr, 9))
        return s.getsockname()[0]
    except OSError:
        return '127.0.0.1'
    finally:
        s.close()


class Store:
    """Registered PSPs, keyed by MAC. The file holds the PSPs' shared keys: keep it private."""

    def __init__(self, path):
        self.path = path
        self.lock = threading.Lock()

    def load(self):
        try:
            with open(self.path) as f:
                return json.load(f)
        except (OSError, ValueError):
            return {}

    def add(self, rec):
        with self.lock:
            data = self.load()
            data[rec['ETHER_MAC_ADDR_P']] = rec
            if self.path:
                os.makedirs(os.path.dirname(self.path) or '.', exist_ok=True)
                tmp = self.path + '.tmp'
                fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
                with os.fdopen(fd, 'w') as f:
                    json.dump(data, f, indent=1)
                os.replace(tmp, self.path)


class BaseStation:
    def __init__(self, name='WiliMini LF', identifier=None, model='LFSERVER-JP',
                 softver='1.000', mode='REGISTRATION', netav_port=7778, code=None,
                 nonce=None, host=None, max_monitors=8, store=None):
        if lp.region_of(model) == 0:
            raise ValueError('model must end with JP, US, TW, KR or EU (doc 4.7)')
        if mode not in lp.MODES:
            raise ValueError(f'mode must be one of {", ".join(lp.MODES)}')
        self.name = name
        self.identifier = identifier or ('WM' + secrets.token_hex(6).upper())
        self.model = model
        self.softver = softver
        self.mode = mode
        self.netav_port = netav_port
        self.code = code
        self.nonce = nonce or secrets.token_hex(8)
        self.host = host
        self.max_monitors = max_monitors
        self.store = store or Store(None)
        self.mac_b = hashlib.md5(self.identifier.encode()).hexdigest()[:12].upper()
        self.registered = threading.Event()

    # ------------------------------------------------------------ discovery
    def notify_for(self, peer_ip):
        return lp.build_notify({
            'Version': '1.0.1',
            'SoftVersion': self.softver,
            'NetAV_Host': self.host or local_ip_towards(peer_ip),
            'NetAV_Port': str(self.netav_port),
            'Identifier': self.identifier,
            'BaseStation_Mode': self.mode,
            'Model': self.model,
            'Nonce': self.nonce,
            'Nickname': self.name,
        })

    def handle_search(self, data, peer, sock):
        if lp.parse_search(data) is None:
            return
        log(f'SEARCH from {peer[0]}:{peer[1]}; answering ({self.mode})')
        # The PSP reads replies on its sending socket: answer unicast to its source.
        sock.sendto(self.notify_for(peer[0]), peer)

    # ------------------------------------------------------------ registration
    def password_for(self, user):
        if user == lp.USER_EASY:
            return lp.easy_password(self.nonce) if self.mode == 'REGISTRATION' else None
        if user == lp.USER_NORMAL:
            return self.code
        return None

    def register(self, fields, peer_ip, user):
        """Returns (status line, plaintext reply fields or None)."""
        missing = [k for k in lp.REQUEST_FIELDS[2:] if not fields.get(k)]
        if missing:
            log('registration request lacks', ', '.join(missing))
            return 'Registration NG: bad request', None
        known = self.store.load()
        mac = fields['ETHER_MAC_ADDR_P']
        if mac not in known and len(known) >= self.max_monitors:
            return 'Registration NG: exceeds maximum monitors', None
        rec = {k: fields[k] for k in lp.REQUEST_FIELDS if k in fields}
        rec.update(registered_from=peer_ip, method=user, time=int(time.time()))
        self.store.add(rec)
        self.registered.set()
        log(f'registered PSP {mac} ({fields.get("INFO_MODEL_P")}, alias {fields.get("ALIAS")!r})')
        return 'Registration OK', {
            'REGISTRATION_VER': fields.get('REGISTRATION_VER', '1.0.5.0')[:15],
            'ALIAS': fields.get('ALIAS', '')[:19],
            'ETHER_MAC_ADDR_B': self.mac_b,
            'INFO_SERIAL_B': self.identifier[:15],
            'INFO_MODEL_B': self.model[:15],
        }


class _Conn(socketserver.StreamRequestHandler):
    timeout = 30

    def setup(self):
        super().setup()
        self.challenge = None

    def _headers(self):
        line = self.rfile.readline(4096)
        if not line:
            return None
        req = line.decode('latin-1').strip()
        hdrs = {}
        while True:
            h = self.rfile.readline(4096)
            if not h or h in (b'\r\n', b'\n'):
                break
            k, _, v = h.decode('latin-1').partition(':')
            hdrs[k.strip().lower()] = v.strip()
        return req, hdrs

    def _body(self, hdrs):
        if 'chunked' in hdrs.get('transfer-encoding', '').lower():
            out = b''
            while True:
                size = int(self.rfile.readline(64).split(b';')[0].strip() or b'0', 16)
                if size == 0:
                    self.rfile.readline(64)  # final CRLF ("0\r\n\r\n")
                    return out
                out += self.rfile.read(size)
                self.rfile.readline(64)
        n = int(hdrs.get('content-length', '0') or 0)
        return self.rfile.read(n) if n > 0 else b''

    def _send(self, status, reason, body=b'', extra=()):
        h = [f'HTTP/1.1 {status} {reason}', 'Server: WiliMini-LF',
             f'Content-Length: {len(body)}', 'Connection: Keep-Alive'] + list(extra)
        self.wfile.write(('\r\n'.join(h) + '\r\n\r\n').encode() + body)
        self.wfile.flush()

    def handle(self):
        bs = self.server.bs
        peer = self.client_address[0]
        while True:
            try:
                got = self._headers()
            except (OSError, ValueError):
                return
            if got is None:
                return
            req, hdrs = got
            parts = req.split()
            if len(parts) < 2 or not parts[1].endswith(lp.REG_PATH):
                self._send(404, 'Not Found')
                return
            body = self._body(hdrs) if parts[0] == 'POST' else b''
            if parts[0] == 'GET' and bs.mode != 'REGISTRATION' and not bs.code:
                # The PSP maps a 503 reason phrase only on this first reply (doc 4.3).
                self._send(503, 'Service Unavailable (disabled)')
                continue
            if parts[0] == 'GET' or 'authorization' not in hdrs:
                self.challenge = secrets.token_hex(16)  # 32 characters: the PSP's limit
                log(f'{peer}: {parts[0]} {parts[1]} -> 401 challenge')
                self._send(401, 'Unauthorized', extra=[
                    f'WWW-Authenticate: Digest realm="LocationFree", nonce="{self.challenge}", '
                    'algorithm=MD5, qop="auth"'])
                continue
            self._post(bs, peer, hdrs, body)

    def _post(self, bs, peer, hdrs, body):
        a = lp.parse_digest_params(hdrs['authorization'])
        user = a.get('username', '')
        password = bs.password_for(user)
        if password is None:
            log(f'{peer}: {user!r} not accepted now')
            self._send(401, 'Unauthorized')
            return
        ok = False
        if self.challenge and a.get('nonce') == self.challenge:
            for method in ('GET', 'POST'):  # the PSP uses GET (doc 4.3)
                want = lp.digest_response(user, a.get('realm', ''), password, a['nonce'],
                                          a.get('nc', ''), a.get('cnonce', ''),
                                          a.get('qop', ''), a.get('uri', ''), method)
                ok = ok or secrets.compare_digest(want, a.get('response', ''))
        if not ok:
            log(f'{peer}: wrong code or digest for {user}')
            self._send(401, 'Unauthorized')
            return
        fields = lp.parse_lines(lp.server_decrypt_request(body, password))
        status, reply = bs.register(fields, peer, user)
        out = status.encode() + b'\r\n'
        if reply:
            out += lp.server_encrypt_reply(lp.build_reply_plaintext(reply), password)
        self._send(200, 'OK', out)


class _TCP(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


class _UDP(socketserver.ThreadingUDPServer):
    allow_reuse_address = True
    daemon_threads = True


class _Search(socketserver.BaseRequestHandler):
    def handle(self):
        data, sock = self.request
        self.server.bs.handle_search(data, self.client_address, sock)


def start(bs, bind='', discovery_port=lp.DISCOVERY_PORT):
    """Start both listeners in background threads; returns (udp, tcp) servers."""
    tcp = _TCP((bind, bs.netav_port), _Conn)
    tcp.bs = bs
    bs.netav_port = tcp.server_address[1]
    udp = _UDP((bind, discovery_port), _Search)
    udp.bs = bs
    for s in (udp, tcp):
        threading.Thread(target=s.serve_forever, daemon=True).start()
    return udp, tcp


def cmd_serve(a):
    bs = BaseStation(name=a.name, identifier=a.identifier, model=a.model, mode=a.mode.upper(),
                     netav_port=a.port, code=a.code, nonce=a.nonce, host=a.host,
                     store=Store(a.store))
    udp, tcp = start(bs, a.bind, a.discovery_port)
    log(f'base station {bs.identifier} model {bs.model}, mode {bs.mode}')
    log(f'discovery on UDP {udp.server_address[1]}, registration on TCP {bs.netav_port}')
    if bs.mode == 'REGISTRATION':
        log(f'easy registration open; nonce {bs.nonce}')
    if bs.code:
        log('normal registration (REGISTME.ERD) accepted with the configured code')
    log(f'registrations are saved to {a.store} (contains PSP keys; keep it private)')
    try:
        if a.once:
            bs.registered.wait()
            time.sleep(0.5)
        else:
            threading.Event().wait()
    except KeyboardInterrupt:
        pass


def cmd_make_erd(a):
    blob = lp.make_erd(a.domain, a.port, a.code, a.model, a.softver, a.identifier)
    with open(a.output, 'wb') as f:
        f.write(blob)
    print(f'wrote {a.output} ({len(blob)} bytes); copy it to '
          'ms0:/MSSONY/LF/REGISTER/REGISTME.ERD (ef0: on PSP Go)')


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('serve', help='run the base station')
    s.add_argument('--mode', default='registration',
                   choices=['registration', 'normal', 'setup'],
                   help='BaseStation_Mode to announce; easy registration needs "registration"')
    s.add_argument('--code', help='registration code for REGISTME.ERD (normal) registration')
    s.add_argument('--nonce', help='discovery Nonce (easy registration code); random if unset')
    s.add_argument('--name', default='WiliMini LF')
    s.add_argument('--identifier', help='base-station Identifier; random if unset')
    s.add_argument('--model', default='LFSERVER-JP',
                   help='must end with JP, US, TW, KR or EU')
    s.add_argument('--port', type=int, default=7778, help='NetAV (HTTP) port')
    s.add_argument('--host', help='NetAV_Host to announce (default: address toward the PSP)')
    s.add_argument('--bind', default='')
    s.add_argument('--discovery-port', type=int, default=lp.DISCOVERY_PORT)
    s.add_argument('--store', default=DEFAULT_STORE)
    s.add_argument('--once', action='store_true', help='exit after one registration')
    s.set_defaults(fn=cmd_serve)
    e = sub.add_parser('make-erd', help='write REGISTME.ERD for normal registration')
    e.add_argument('--domain', required=True, help='host or IP the PSP should register with')
    e.add_argument('--port', type=int, default=7778)
    e.add_argument('--code', required=True)
    e.add_argument('--model', default='LFSERVER-JP')
    e.add_argument('--softver', default='1.000')
    e.add_argument('--identifier', default='WILIMINI0001')
    e.add_argument('-o', '--output', default='REGISTME.ERD')
    e.set_defaults(fn=cmd_make_erd)
    w = sub.add_parser('easy-password', help='print the easy-registration password')
    w.add_argument('nonce')
    w.set_defaults(fn=lambda a: print(lp.easy_password(a.nonce)))
    a = p.parse_args(argv)
    a.fn(a)


if __name__ == '__main__':
    main()
