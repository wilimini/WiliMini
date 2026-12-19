"""LocationFree base-station protocol pieces, from the PSP 6.61 static analysis.

Section numbers refer to docs/locationfree-protocol-661.md. Functions named
``psp_*`` model what the PSP firmware does, so the tests can drive the server the
way the PSP would. Nothing here has been checked against a real PSP yet.
"""

import hashlib
import os
import struct

try:
    from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
except ImportError:  # pragma: no cover - reported when AES is first used
    Cipher = None

DISCOVERY_PORT = 7777
REG_PATH = '/lfx/registration'
USER_NORMAL = 'lfx_registration'
USER_EASY = 'lfx_easy_registration'
REGION_SUFFIXES = ('JP', 'US', 'TW', 'KR', 'EU')

# ---------------------------------------------------------------- passwords (4.1)

# 92 bytes at 0x603e0 in lftv_middleware.prx, used as the easy-password salt.
EASY_SALT = (b'no acceptable models\n\x00\x00\n\x00invalid registration callback\r\n\x00'
             b'easy registration available\r\n\x00\r\n\x01\x02\x00')
assert len(EASY_SALT) == 0x5c


def _schar(b):
    return b - 256 if b > 127 else b


def easy_password(code):
    """Password for ``lfx_easy_registration``: derived from the discovery Nonce."""
    c = code.encode() if isinstance(code, str) else bytes(code)
    if not c:
        raise ValueError('empty code')
    n = len(c)
    buf = bytearray(c + EASY_SALT)
    x = _schar(buf[0]) % 2**32
    for i in range(len(buf)):
        u = ((_schar(c[x % n]) + x) * 0x6faeb3 + 0x498b21b) % 2**32 % 0xffff
        x = ((_schar(c[u % n]) + u) * 0x50f03 + 0x31547e9) % 2**32 % 0xffff
        buf[i] ^= (c[x % n] ^ x) & 0xff
    return hashlib.md5(bytes(buf)).hexdigest()


# ---------------------------------------------------------------- AES (4.2)

def aes_key(password):
    """strncpy("Sony Location Free TV", 16), then strncpy(password, min(len+1, 16))."""
    key = bytearray(b'Sony Location Fr')
    p = password.encode() + b'\0'
    p = p[:16]
    key[:len(p)] = p
    return bytes(key)


def _ecb(key, data, decrypt):
    if Cipher is None:
        raise RuntimeError('the "cryptography" package is required: pip install cryptography')
    c = Cipher(algorithms.AES(key), modes.ECB())
    op = c.decryptor() if decrypt else c.encryptor()
    return op.update(data) + op.finalize()


def psp_encrypt(plain, password):
    """Body encryption as the PSP does it (0x390a8): a zeroed buffer of
    ((len + 16) / 16) * 16 bytes, of which ceil(len / 16) blocks are encrypted."""
    size = (len(plain) + 16) // 16 * 16
    nblk = (len(plain) + 15) // 16
    buf = plain + b'\0' * (size - len(plain))
    return _ecb(aes_key(password), buf[:nblk * 16], False) + buf[nblk * 16:]


def psp_decrypt(data, length, password):
    """Decryption as the PSP does it (0x38eec): ceil(length / 16) blocks of data."""
    nblk = (length + 15) // 16
    return _ecb(aes_key(password), data[:nblk * 16], True)


def server_decrypt_request(cipher, password):
    """Decrypt a PSP request body and cut it at the first NUL."""
    usable = len(cipher) // 16 * 16
    cipher = cipher[:usable]
    # When len % 16 == 0 the PSP appends one block of plain zeros (4.2).
    if cipher[-16:] == b'\0' * 16:
        cipher = cipher[:-16]
    plain = _ecb(aes_key(password), cipher, True) if cipher else b''
    return plain.split(b'\0', 1)[0]


def server_encrypt_reply(plain, password):
    """Encrypt a reply so it always holds a NUL: the PSP decrypts past its end."""
    buf = plain + b'\0'
    buf += b'\0' * (-len(buf) % 16)
    return _ecb(aes_key(password), buf, False)


# ---------------------------------------------------------------- digest (4.3)

def md5hex(s):
    return hashlib.md5(s.encode() if isinstance(s, str) else s).hexdigest()


def digest_response(user, realm, password, nonce, nc, cnonce, qop, uri, method='GET'):
    """The PSP always uses GET in HA2, even for its POST."""
    ha1 = md5hex(f'{user}:{realm}:{password}')
    ha2 = md5hex(f'{method}:{uri}')
    return md5hex(f'{ha1}:{nonce}:{nc}:{cnonce}:{qop}:{ha2}')


def parse_digest_params(value):
    """Ordinary parser for an Authorization: Digest header (server side)."""
    v = value.strip()
    if v[:6].lower() == 'digest':
        v = v[6:]
    out, i, n = {}, 0, len(v)
    while i < n:
        while i < n and v[i] in ' ,\t':
            i += 1
        j = v.find('=', i)
        if j < 0:
            break
        name = v[i:j].strip().lower()
        i = j + 1
        if i < n and v[i] in '"\'':
            q = v[i]
            k = v.find(q, i + 1)
            k = n if k < 0 else k
            out[name] = v[i + 1:k]
            i = k + 1
        else:
            k = i
            while k < n and v[k] not in ', \t':
                k += 1
            out[name] = v[i:k]
            i = k
    return out


def psp_parse_challenge(value):
    """Model of 0x39670/0x39450: strstr per name, value quoted or up to ', \\t\\r\\n',
    truncated to the PSP's buffer sizes. 'nonce=' preceded by 'c' is skipped once."""
    sizes = [('realm=', 0x20), ('cnonce=', 0x21), ('nonce=', 0x21), ('algorithm=', 8),
             ('domain=', 0x10), ('qop=', 8)]
    out = {}
    for name, size in sizes:
        p = value.find(name)
        if p < 0:
            out[name[:-1]] = ''
            continue
        if name == 'nonce=' and p > 0 and value[p - 1] == 'c':
            p = value.find(name, p + 1)
            if p < 0:
                out[name[:-1]] = ''
                continue
        s = p + len(name)
        if s < len(value) and value[s] in '"\'':
            delims, s = value[s], s + 1
        else:
            delims = ', \t\r\n'
        e = s
        while e < len(value) and value[e] not in delims:
            e += 1
        out[name[:-1]] = value[s:min(e, s + size - 1)]
    return out


# ---------------------------------------------------------------- bodies (4.3, 4.5)

REQUEST_FIELDS = ('REGISTRATION_VER', 'ACCEPTABLE_MODEL', 'ALIAS', 'ETHER_MAC_ADDR_P',
                  'WLAN_MAC_ADDR_P', 'INFO_SERIAL_P', 'INFO_MODEL_P', 'LFX_SHRD_KEY_1')

# Reply names the PSP stores, with buffer sizes including the NUL (0x35ed8).
REPLY_FIELDS = (('STATUS', 2), ('REGISTRATION_VER', 16), ('ALIAS', 20),
                ('ETHER_MAC_ADDR_B', 16), ('INFO_SERIAL_B', 16), ('INFO_MODEL_B', 16))


def build_request_plaintext(identity, alias='Primary Monitor',
                            reg_ver='1.0.5.0', acceptable='!*TW==1.0.3.0,*'):
    vals = dict(identity)
    vals.update(REGISTRATION_VER=reg_ver, ACCEPTABLE_MODEL=acceptable, ALIAS=alias)
    return ''.join(f'{k}: {vals[k]}\n' for k in REQUEST_FIELDS).encode()


def parse_lines(text):
    """'NAME: value' lines, split at the first ':' with leading spaces removed."""
    out = {}
    for line in text.decode('latin-1').replace('\r', '\n').split('\n'):
        if ':' in line:
            k, v = line.split(':', 1)
            out[k.strip()] = v.lstrip(' ')
    return out


def build_reply_plaintext(fields):
    sizes = dict(REPLY_FIELDS)
    for k, v in fields.items():
        if k in sizes and len(v) > sizes[k] - 1:
            raise ValueError(f'{k} longer than {sizes[k] - 1} characters')
        if ':' in k or '\n' in v or '\r' in v:
            raise ValueError(f'bad reply field {k!r}')
    return ''.join(f'{k}: {v}\n' for k, v in fields.items()).encode()


def psp_parse_reply(plain):
    """Model of 0x35ed8: returns (code, fields). code 0 = OK, 7 = bad request.
    Lines end at '\\r' or '\\n'; a final line without a break is ignored."""
    text = plain.split(b'\0', 1)[0].decode('latin-1')
    sizes = dict(REPLY_FIELDS)
    got = {}
    while True:
        m = min((i for i in (text.find('\r'), text.find('\n')) if i >= 0), default=-1)
        if m < 0:
            return 0, got
        line = text[:m]
        text = text[m + 2:] if text[m:m + 2] == '\r\n' else text[m + 1:]
        if ':' not in line:
            return 7, got
        name, val = line.split(':', 1)
        if name in sizes and name not in got:
            got[name] = val.lstrip(' ')[:sizes[name] - 1]
            if len(got) > 5:
                return 0, got


# ---------------------------------------------------------------- identity (4.8)

def identity_from_mac(mac, model='PSP-R0000JP'):
    """Values a PSP sends, derived from its WLAN MAC (sysInfoWriteMAC and friends).
    INFO_SERIAL_P's letter case is not certain; lower case is assumed here."""
    mac = bytes(mac)
    m = mac.hex().upper()
    key = b''.join(hashlib.md5((m + s).encode()).digest()
                   for s in ('saito', 'obys', 'motohasi', 'onishi'))
    return {'ETHER_MAC_ADDR_P': m, 'WLAN_MAC_ADDR_P': m, 'INFO_SERIAL_P': m.lower(),
            'INFO_MODEL_P': model, 'LFX_SHRD_KEY_1': key.hex().upper()}


def streaming_credentials(reg):
    """Tunnel login and session-key seed for a registered PSP (section 5.2)."""
    key = reg['LFX_SHRD_KEY_1']
    return {'username': reg['ETHER_MAC_ADDR_P'],
            'password': reg['INFO_SERIAL_P'] + key[21:53],
            'session_key_suffix': key[53:85]}


# ---------------------------------------------------------------- discovery (3)

NOTIFY_REQUIRED = ('Version', 'NetAV_Host', 'NetAV_Port', 'Identifier',
                   'BaseStation_Mode', 'Model', 'Nonce')
MODES = {'NORMAL': 0, 'REGISTRATION': 1, 'SETUP': 2}


def build_search(mode=0, model=None):
    s = 'SEARCH LocationFree_BaseStation\r\nVersion: 1.0.1\r\n'
    if model:
        s += f'Model: {model}\r\n'
    s += {1: 'Port: 7777\r\n\r\n', 2: 'Port: 7777 b\r\n\r\n'}.get(mode, '\r\n')
    return s.encode()


def parse_search(data):
    if not data.startswith(b'SEARCH LocationFree_BaseStation'):
        return None
    return parse_lines(data.split(b'\n', 1)[1] if b'\n' in data else b'')


def build_notify(fields):
    for k in NOTIFY_REQUIRED:
        if k not in fields:
            raise ValueError(f'NOTIFY needs {k}')
    lines = ['NOTIFY LocationFree_BaseStation'] + [f'{k}: {v}' for k, v in fields.items()]
    return ('\r\n'.join(lines) + '\r\n\r\n').encode()


def region_of(model):
    """Region class from the last two characters of a model (0x309cc, 0x33b18)."""
    return {s: i + 2 for i, s in enumerate(REGION_SUFFIXES)}.get(model[-2:], 0)


def psp_parse_notify(data, sender_ip):
    """What the player keeps from a NOTIFY. None if it would be dropped."""
    if not data.startswith(b'NOTIFY LocationFree_BaseStation'):
        return None
    f = parse_lines(data.split(b'\n', 1)[1] if b'\n' in data else b'')
    if any(k not in f for k in NOTIFY_REQUIRED):
        return None
    return {'sender_ip': sender_ip, 'host': f['NetAV_Host'][:0x32],
            'port': int(f['NetAV_Port']), 'identifier': f['Identifier'][:0x1e],
            'mode': MODES.get(f['BaseStation_Mode'], 3), 'model': f['Model'][:0x16],
            'nonce': f['Nonce'][:0x1f], 'softver': f.get('SoftVersion', '1.000')[:6],
            'region': region_of(f['Model'][:0x16])}


# ---------------------------------------------------------------- REGISTME.ERD (4.7)

ERD_MAGIC = bytes.fromhex('1111924f')
_ERD_OUTER_KEY = hashlib.md5(b'LFpsplfPSP').digest()
ERD_KEYS = (('DOMAIN', 0x33), ('PORT', None), ('PASSWORD', 0x3f), ('MODEL', 0x17),
            ('SOFTVER', 7), ('ID', 0x1f))


def _kidx(i, n):
    return (i + i // 17 + i // 277) % n


def _erd_inner(data, key8):
    return bytes(b ^ key8[_kidx(i, 8)] for i, b in enumerate(data))


def _erd_outer(data, decrypt):
    out = bytearray()
    for off in range(0, len(data), 16):
        plain = bytearray()
        for j in range(16):
            k = _ERD_OUTER_KEY[_kidx(off + j, 16)]
            ks = hashlib.md5(bytes(plain) + bytes([k])).digest()[0]
            b = data[off + j] ^ ks
            plain.append(b if decrypt else data[off + j])
            out.append(b)
    return bytes(out)


def make_erd(domain, port, password, model, softver='1.000', ident='WILIMINI0001',
             key8=None):
    vals = {'DOMAIN': domain, 'PORT': str(int(port)), 'PASSWORD': password,
            'MODEL': model, 'SOFTVER': softver, 'ID': ident}
    for k, limit in ERD_KEYS:
        v = vals[k]
        if limit is not None and len(v) > limit - 1:
            raise ValueError(f'{k} longer than {limit - 1} characters')
        if '\r' in v or '\n' in v or '\0' in v:
            raise ValueError(f'bad {k}')
    if not region_of(model):
        raise ValueError('MODEL must end with JP, US, TW, KR or EU')
    text = ''.join(f'{k}:{vals[k]}\r\n' for k, _ in ERD_KEYS).encode() + b'\0'
    key8 = os.urandom(8) if key8 is None else key8
    body = (key8 + struct.pack('>H', len(text)) + b'\0\0' +
            hashlib.md5(text).digest()[:4] + _erd_inner(text, key8))
    body += b'\0' * (-len(body) % 16)
    blob = ERD_MAGIC + _erd_outer(body, False)
    if len(blob) > 0x400:
        raise ValueError('REGISTME.ERD would exceed the 0x400 bytes the player reads')
    return blob


def psp_read_erd(blob):
    """Model of 0x34afc + 0x32e10. Returns a dict or raises ValueError."""
    blob = blob[:0x400]
    if blob[:4] != ERD_MAGIC or (len(blob) - 4) % 16:
        raise ValueError('bad container')
    d = _erd_outer(blob[4:], True)
    n = (d[8] << 8) | d[9]
    if n > len(blob) - 0x14:
        raise ValueError('bad length')
    text = _erd_inner(d[16:16 + n], d[:8])
    if hashlib.md5(text).digest()[:4] != d[12:16]:
        raise ValueError('bad checksum')
    text = text.split(b'\0', 1)[0].decode('latin-1')
    limits = dict(ERD_KEYS)
    out = {}
    while text:
        k, sep, rest = text.partition(':')
        if not sep or k not in limits:
            raise ValueError(f'unknown key {k!r}')
        v, crlf, text = rest.partition('\r\n')
        if not crlf:
            raise ValueError('value without CRLF')
        out[k] = int(v) if limits[k] is None else v[:limits[k] - 1]
    return out
