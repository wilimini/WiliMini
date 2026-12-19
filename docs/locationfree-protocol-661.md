# LocationFree Player on PSP 6.61: protocol notes (draft)

The goal is a server that acts as a LocationFree base station (LF-B1, LF-PK1 and similar),
so the PSP's built-in LocationFree Player can play video from a computer. This document
records what static analysis of firmware 6.61 has established so far. Nothing here has
been tested against a PSP or a real base station.

Tags: **[static]** read from the code; **[inferred]** a reasonable reading not fully
traced; **[open]** not yet analysed.

## 1. Modules

| Module | Size | Role |
| --- | --- | --- |
| `vsh/module/lftv_plugin.prx` | 19 KB | XMB entry point |
| `vsh/module/lftv_main_plugin.prx` | 440 KB | Player UI, settings, remote-control panels (`lftv_rmc_*.rco`) |
| `vsh/module/lftv_middleware.prx` | 456 KB | `sceVshLftvMw`: discovery, registration, HTTP tunnel, RTSP, RTP depacketising, MPEG-4/H.264 and AAC decoding |

The middleware reports `NetAV Version cuzco_0.386`. Its strings name the parts: a NetAV
client (`tNetAV`, `NetAVDemux`, `NetAVVideoDecoder`), an RTSP client inside an HTTP tunnel
(`LFX HTTP Tunnel Client 1`), digest authentication (`HTTPClient_Digest`), and an LFX
message channel (`/lfxmsg`).

## 2. Method

The PRX was relocated to fixed addresses with
[`tools/me-firmware-re/prx2bin.py`](../tools/me-firmware-re/prx2bin.py). That puts
segment 0 at 0 and segment 1 at `0x621c0`, and applies all 15,376 relocations, including
HI16/LO16 pairs. The image was then decompiled with Ghidra 11.4.2 headless, using the
`MIPS:LE:32` processor with its EABI compiler spec: the PSP passes arguments 5–8 in
`$t0`–`$t3`, which the default o32 spec drops.

Import names come from the NID database. Addresses below are in that relocated image.

## 3. Discovery **[static]**

The player finds base stations over UDP. The search (`0x3ca88`) is sent to port 7777
(`0x1e61`):

```
SEARCH LocationFree_BaseStation\r\n
Version: 1.0.1\r\n
Model: <model>\r\n          (only when set)
Port: 7777\r\n\r\n          (or "Port: 7777 b\r\n\r\n" in one mode; otherwise a bare "\r\n")
```

A reply must start with `NOTIFY LocationFree_BaseStation`. It is parsed as `Name: value`
lines (`0x3c2c8`) and accepted only if all seven required fields are present:

| Field | Required | Stored |
| --- | --- | --- |
| `Version` | yes | 7 chars |
| `NetAV_Host` | yes | 51 chars |
| `NetAV_Port` | yes | integer |
| `Identifier` | yes | 31 chars |
| `BaseStation_Mode` | yes | `NORMAL` = 0, `REGISTRATION` = 1, `SETUP` = 2, other = 3 |
| `Model` | yes | 23 chars |
| `Nonce` | yes | 32 chars |
| `SoftVersion`, `DDNS_Enable`, `URL`, `Nickname`, `Compatibility`, `NetAV_Test`, `NETIF` | no | |

The sender's IP address is stored with the reply.

The search goes out from an unbound UDP socket with `SO_BROADCAST` set (`0x3c9b8`), so
its source port is random. The search is sent to port 7777 at a per-interface target
address (normally broadcast). The reply is read with `recvfrom` on the same socket, so
a base station must answer **unicast to the source address and port of the `SEARCH`**.
The `Port:` line is added only in search modes 1 and 2, and its value is the constant 7777.

The player (`0x309cc`) reads a region from the last two characters of `Model`: `JP`, `US`,
`TW`, `KR` or `EU`, upper case only. Any other ending gives region 0, and registration then
stops with `0x80108A77` (section 4.6). When `NETIF` is missing, the player uses `0x98`.

## 4. Registration **[static]**

A base-station server built from sections 3 and 4 is in
[`tools/locationfree/`](../tools/locationfree/README.md).

Registration pairs the PSP with a base station over HTTP on the base station's NetAV
port. The middleware contains two clients for it. **Only client A is used in 6.61.**

- **A. "LFX Registration"** (`0x3a1e0`). The registration object (function table
  `0x61248`) has methods `0x31868` (easy, slot `+0x1c`) and `0x31958` (normal, slot
  `+0x20`). The player reaches them through the middleware exports `C31DB15F` (easy,
  `0x306b4`) and `BF50FCE1` (normal, `0x30724`). The PSP stores the result in
  `regist.cfg` itself.
- **B. NetAV registration** (`0xe6cc`, NetAV function table `0x61758`, slots `+0x38` and
  `+0x3c`). This is dead code. The player gets the NetAV object only through `0x1c4`
  and calls only slots `+0xc` to `+0x34`. Section 4.4 is kept for reference.

The player starts registration in two ways. Easy registration uses discovery
(section 4.6). Normal registration uses a file (section 4.7).

### 4.1 Username and password

| Mode | Digest username | Password |
| --- | --- | --- |
| normal | `lfx_registration` | `PASSWORD` from `REGISTME.ERD` (section 4.7) |
| easy | `lfx_easy_registration` | derived from the discovery `Nonce` (below, section 4.6) |

**Easy-registration password** (`0x367e4`): the result is 32 lower-case hex digits.

```python
SALT = (b'no acceptable models\n\x00\x00\n\x00invalid registration callback\r\n\x00'
        b'easy registration available\r\n\x00\r\n\x01\x02\x00')    # 92 bytes at 0x603e0
def easy_password(code: str) -> str:
    c = code.encode(); n = len(c)
    buf = bytearray(c + SALT)
    x = buf[0]
    for i in range(len(buf)):                       # 32-bit unsigned arithmetic
        u = ((c[x % n] + x) * 0x6faeb3 + 0x498b21b) % 2**32 % 0xffff
        x = ((c[u % n] + u) * 0x50f03 + 0x31547e9) % 2**32 % 0xffff
        buf[i] ^= c[x % n] ^ (x & 0xff)
    return hashlib.md5(bytes(buf)).hexdigest()
```

The code's bytes are signed `char`s on the PSP. This only matters for non-ASCII codes.

### 4.2 AES key and body encryption

Both clients encrypt with AES-128 in ECB mode (a Rijndael implementation, key schedule
at `0x24c08`). The key is built like this (`0x390a8`, `0x38eec`):

```
key = "Sony Location Fr"                  (strncpy of "Sony Location Free TV", 16)
strncpy(key, password, min(len(password) + 1, 16))
```

A 4-digit code `1234` therefore gives `"1234\0Location Fr"`. An easy-registration password
is 32 hex digits, so only its first 16 characters are used.

To encrypt, the plaintext is placed in a zeroed buffer of `((len + 16) / 16) * 16` bytes,
and `ceil(len / 16)` blocks are encrypted. When `len` is a multiple of 16, the last
block of the buffer is sent as plain zeros. To decrypt, the PSP processes
`ceil(len / 16)` blocks of whatever it received.

### 4.3 Client A exchange (`0x3a1e0`)

1. ```
   GET /lfx/registration HTTP/1.1
   Host: <host>:<port>
   User-Agent: LFXStreamingClient
   Proxy-Connection: Keep-Alive
   Connection: Keep-Alive
   Pragma: no-cache
   Cache-control: no-cache, no-store
   ```
   (With a proxy, the request line has `<host>:<port>/lfx/registration`.)

   The reply must be `401` with `WWW-Authenticate` carrying a non-empty `nonce`. The
   PSP reads `realm` (31 characters at most), `nonce` (32), `qop` (7) and also
   `algorithm` and `domain`. A `503` is mapped to an error by its reason phrase:

   - `Unauthorized`
   - `Incompatible`
   - `Service Unavailable (in use)`
   - `Service Unavailable (connection mode)`
   - `Service Unavailable (setting mode)`
   - `Service Unavailable (registration mode)`
   - `Service Unavailable (disabled)`
   - `Service Unavailable (version up)`
   - `Service Unavailable`

   Any other status fails. The PSP does not read a body after this `401`, so it should
   carry `Content-Length: 0`; the `POST` follows on the same connection. The challenge
   values are found with `strstr` (`0x39450`). A value is either quoted, or ends at one of
   `, \t\r\n`. A `nonce=` preceded by `c` is skipped once, so `cnonce=` is not mistaken
   for it.

2. The PSP then sends this request and its body (`0x3a0ec`):
   ```
   POST /lfx/registration HTTP/1.1
   Host: …   User-Agent: LFXStreamingClient   Proxy-Connection / Connection: Keep-Alive
   Authorization: Digest username="…", realm="…", uri="/lfx/registration", algorithm=MD5,
       nonce="…", cnonce="…", qop="<qop from the challenge>", nc=00000001, response="…"
   Pragma / Cache-control
   Transfer-Encoding: chunked
   ```
   (The `Authorization` header is one line on the wire.)

   - `nc` is **decimal** (`%08d`) and starts at 1.
   - `response = MD5(HA1:nonce:nc:cnonce:qop:HA2)`, with `HA1 = MD5(user:realm:password)`
     and `HA2 = MD5("GET:" + uri)`. The method in `HA2` is `GET` even though the request
     is a POST. All values are lower-case hex.
   - The `cnonce` is the MD5 of two random numbers.
   - The body is one chunk, followed by the `0` chunk. It holds the encrypted plaintext
     (`0x36b9c`):

   ```
   REGISTRATION_VER: 1.0.5.0            (or the value saved in regist.cfg)
   ACCEPTABLE_MODEL: !*TW==1.0.3.0,*    (default)
   ALIAS: <alias passed by the caller>  (template default "Primary Monitor")
   ETHER_MAC_ADDR_P: <12 hex digits>
   WLAN_MAC_ADDR_P: <12 hex digits>
   INFO_SERIAL_P: <serial>
   INFO_MODEL_P: <model>
   LFX_SHRD_KEY_1: <hex>
   ```
   Extra lines from an optional buffer may follow. The values come from the PSP's system
   information (`0x36294`, with ids `0`, `0x200`, `0x700`, `0x780` and `0x400`).

3. The reply must be `200`; a `401` means a wrong code. The body (chunked or by
   `Content-Length`) is checked as follows:
   - `Registration OK` + line break, optionally followed by the encrypted reply (4.5).
     The PSP decrypts what follows the first line break and stores the fields.
   - `Registration NG: duplicated`
   - `Registration NG: bad request`
   - `Registration NG: write failed`
   - `Registration NG: exceeds maximum monitors`
   - `Registration NG: incompatible version`
   - `Registration NG: incompatible model`
   - `Registration NG: registration disabled`

   Each `Registration NG` line maps to its own error.

   With `Content-Length` the PSP reads exactly that many bytes. With chunked encoding it
   reads `%x` size lines and expects `0\r\n\r\n` at the end. The line break after
   `Registration OK` may be `\r\n`, `\r` or `\n` (`0x359ec`). The PSP then decrypts
   `ceil(total / 16)` blocks starting after the break, where `total` is the length of the
   **whole** body. This runs past the end of the ciphertext, so the plaintext must contain
   a NUL. The reply lines must each end with a line break: a final line without one is
   ignored, and a line without `:` makes the PSP report `bad request`.

Client A does not check `Authentication-Info`.

### 4.4 Client B exchange (`0xe6cc`, unused)

The player never calls this client. The notes below describe the code only.

The URL is the same, `/lfx/registration`. The request sequence matches client A, with
these differences:

- the body comes from `0xf650` (format below);
- the digest is built by `0x1e0d0` (section 5.2 rules, but with the real method and URI);
- the `200` reply must carry `Authentication-Info` with the client's `cnonce` and `nc`;
- the whole reply body is decrypted and returned to the caller.

The body format:

```
REGISTRATION_VER: 1.0.1
ACCEPTABLE_MODEL: *
ALIAS: %s
ETHER_MAC_ADDR_P: %s
WLAN_MAC_ADDR_P: %s
INFO_SERIAL_P: %s
INFO_MODEL_P: %s
LFX_SHRD_KEY_1: %s
```

The identity it sends is set by the plugin through `0xbe8`. Each value is a
NUL-terminated string checked against its size:

| Field | Size | Notes |
| --- | --- | --- |
| `ALIAS` | 16 | |
| `ETHER_MAC_ADDR_P` | 13 | 12 hex digits, upper case (`%02X`) |
| `WLAN_MAC_ADDR_P` | 13 | 12 hex digits |
| `INFO_SERIAL_P` | 17 | |
| `INFO_MODEL_P` | 17 | |
| `LFX_SHRD_KEY_1` | 129 | 128 hex digits: a 64-byte key the PSP keeps |

The built-in defaults (used before the plugin sets anything) are `PSP-OTW`,
`343332313000`, `P0000001`, `PSP-JP` and the hex of `"0123456789…"`.

### 4.5 Reply content

The decrypted reply is `NAME: value` lines, split at the first `:` with leading spaces
removed (`0x35ed8`). Up to six known names are read into fixed buffers; each size
includes the NUL:

| Name | Size |
| --- | --- |
| `STATUS` | 2 |
| `REGISTRATION_VER` | 16 |
| `ALIAS` | 20 |
| `ETHER_MAC_ADDR_B` | 16 |
| `INFO_SERIAL_B` | 16 |
| `INFO_MODEL_B` | 16 |

Client A writes these to `regist/00/…` in `regist.cfg` and sets `STATUS` to `2` itself
(`0x37198`). The plaintext should be NUL-padded, because the PSP decrypts slightly more
than the reply's length.

### 4.6 Easy registration (player `0x440c4` → `0x43b0c` → `0x443cc`)

1. The player goes through the discovered base stations. It keeps the ones with
   `BaseStation_Mode: REGISTRATION` whose `Identifier` differs from the stored one.
   More than one match fails with `0x80108A64`, so exactly one base station may be in
   registration mode.
2. It copies the fields it needs from that NOTIFY:

   | Player field | Source |
   | --- | --- |
   | host | the **sender IP** of the NOTIFY (not `NetAV_Host`) |
   | port | `NetAV_Port` |
   | code | `Nonce` |
   | model, identifier | `Model`, `Identifier` |
   | software version | `SoftVersion` (default `1.000`) |
   | connection flags | `NETIF` bits 2–3 |

3. Before it registers, the player reads the SSID and WEP key of network setting 0
   (`sceUtilityGetNetParam`). It then connects with a temporary profile named
   `LocationFree_AP` built from them (`0x46898`, up to three tries). This reconnects to the
   PSP's current network, so the server does not need its own access point.
4. It calls `C31DB15F(alias, host, port, code)`. On error -4 it retries up to three times.

So the easy-registration password is `easy_password(Nonce)` (section 4.1), and the
server must answer `/lfx/registration` on `NetAV_Port` at the address its NOTIFY came from.

### 4.7 Normal registration: `REGISTME.ERD`

Normal registration takes everything from the file
`ms0:/MSSONY/LF/REGISTER/REGISTME.ERD` (`ef0:` on PSP Go). No discovery is needed. The
player reads up to 0x400 bytes and parses them with export `89DC95D4` (`0x33958`). It
then calls `BF50FCE1(alias, DOMAIN, PORT, PASSWORD)`.

**Container** (`0x34afc`):

| Offset | Content |
| --- | --- |
| 0 | magic `11 11 92 4F` |
| 4 | N × 16 bytes of outer ciphertext; the file length minus 4 must be a multiple of 16 |

The steps in order:

1. Decrypt the outer layer (`0x35884` / `0x35660`). The key is `K = MD5("LFpsplfPSP")`
   (raw bytes, `0x353c0`). Each block is 16 bytes at offset `off`. For byte `j`, with
   `i = off + j`:
   `p[j] = c[j] ^ MD5(p[0:j] || K[(i + i//17 + i//277) % 16])[0]`, where `p[0:j]` is
   the plaintext already recovered in this block. Encryption uses the same formula
   with the plaintext.
2. The decrypted bytes hold:

   | Offset | Content |
   | --- | --- |
   | 0–7 | inner key (8 bytes) |
   | 8–9 | payload length, big-endian; must be ≤ file length − 0x14 |
   | 0xa–0xb | unused |
   | 0xc–0xf | first 4 bytes of MD5(payload plaintext) |
   | 0x10– | payload |

3. Decrypt the payload (`0x35094`): `payload[i] ^= key8[(i + i//17 + i//277) % 8]`.
4. Check the MD5 prefix.

**Payload** (`0x32e10`): `KEY:value\r\n` lines in any order, ending with a NUL. There is
no space after the colon, and every value must end with `\r\n`. An unknown key fails
with -14.

| Key | Max length | Player use |
| --- | --- | --- |
| `DOMAIN:` | 0x33 | host to register with (name or IP) |
| `PORT:` | integer | NetAV port |
| `PASSWORD:` | 0x3f | registration code: the digest password for `lfx_registration` |
| `MODEL:` | 0x17 | base-station model |
| `SOFTVER:` | 7 | base-station software version |
| `ID:` | 0x1f | base-station identifier |

`MODEL` must end with a region suffix: `JP`, `US`, `TW`, `KR` or `EU`, in any case
(export `124EB3A7`, `0x33b18`). Any other ending gives region 0, and the player stops
with `0x80108A77`. After a successful registration the player saves DOMAIN, PORT,
region, SOFTVER and ID as the base station's address (`0x44a74`).

### 4.8 The PSP's identity

The player calls `sysInfoWriteMAC(sceWlanGetEtherAddr())` and related functions. These
fill the values sent in the registration request:

| Field | Value |
| --- | --- |
| `ETHER_MAC_ADDR_P`, `WLAN_MAC_ADDR_P` | the WLAN MAC as 12 hex digits, upper case |
| `INFO_SERIAL_P` | `sceNetEtherNtostr(MAC)` with the colons removed |
| `INFO_MODEL_P` | `PSP-R…` or `PSP-TM…`, chosen by a region value |
| `LFX_SHRD_KEY_1` | 64 bytes, sent as 128 hex digits (see below) |

`LFX_SHRD_KEY_1` is
`MD5(M+"saito") || MD5(M+"obys") || MD5(M+"motohasi") || MD5(M+"onishi")`, where `M` is
the 12 upper-case hex digits of the MAC. The streaming login (section 5.2) uses parts of
this key, so a server that keeps the registration request can log the PSP in later.

## 5. Streaming

### 5.1 Session start **[static]**

The player's connect call (`0x2ae0`) takes the base station's `NetAV_Host` and
`NetAV_Port`, an optional HTTP proxy, and a session flags word:

- **Flag `0x2`: authenticated (normal LocationFree).** The tunnel path is `/connect`,
  tunnel mode 1, with digest authentication. Username = the PSP's `ETHER_MAC_ADDR_P`.
  Password = `INFO_SERIAL_P` followed by characters 21–52 of `LFX_SHRD_KEY_1` (32 hex
  digits; `0xf6b0`). The base station learns all three during registration.
- **Without flag `0x2`:** tunnel mode 2 (no authentication), path `/connect` (or a custom
  path with flag `0x8`).
- **Flag `0x1`:** a second tunnel to `/lfxmsg` carries LFX messages (section 5.7).

`X-SessionCookie` is a short random decimal number (`snprintf("%d", rand())` into four
bytes), the same on every connection of one session.

### 5.2 HTTP tunnel **[static]**

The tunnel is RTSP-over-HTTP in the QuickTime style. It uses two TCP connections to
`NetAV_Host:NetAV_Port`, called B (down) and C (up). Every request carries these headers
(`0x190e0`):

```
User-Agent: LFX HTTP Tunnel Client 1; model=LF-PSP, modeltype=6, generation=3, support=1/2/3, codec=0/2
X-SessionCookie: <cookie>
Pragma: no-cache
Cache-control: no-cache, no-store
Host: <host>                 (left out when a proxy is used; the URI is then absolute)
Content-Length: <n>          (POST only)
Connection: Keep-Alive
Authorization: Digest …      (once authenticated)
```

In mode 1 the sequence is (`0x1a374`):

1. **B:** `GET /netav/message<nc>`. This is the authentication probe. A `401` with
   `WWW-Authenticate: Digest realm=…, nonce=…, qop=auth, algorithm=MD5` makes the client
   repeat the request with `Authorization`. `stale=true` is honoured.
2. **B:** `GET /connect`. The `200` reply's body never ends: it carries RTSP replies and
   `$`-framed media to the PSP. It must not be chunked (a chunked reply is an error).
3. **C:** `GET /netav/message<nc>`, the same probe on the second connection.
4. **C:** `POST /connect` with `Content-Length: 32767`. No reply is read. Every later RTSP
   request is written into this body as base64 (`0x192f8`), in pieces of at most
   187 input bytes. Each piece is encoded on its own, so `=` padding can appear in the
   middle of the stream: the server should decode each four-character group separately.

Mode 2 skips both probes. A reply with `Connection: close` (or `Proxy-Connection: close`)
makes the client reopen the upload connection.

**Reply checks** (`0x19418`): `200` is accepted. `401` triggers digest. `404`, `500` and
`503` are reported as distinct errors. When authenticated, every `200` must carry an
`Authentication-Info` header (`0x1dab8`) with these fields:

- `cnonce`: equal to the client's cnonce;
- `nc`: equal to the client's last `nc` (`%08x`);
- `qop`: if present, it must be `auth`;
- `nextnonce`: if present, it replaces the nonce and resets `nc`.

`rspauth` is not checked.

**Digest** (`0x1dcdc`) follows RFC 2617 with `qop=auth` and MD5:

- `HA1 = MD5(user:realm:password)`, `HA2 = MD5(method:uri)`, and
  `response = MD5(HA1:nonce:nc:cnonce:auth:HA2)`, all as lower-case hex.
- On the tunnel, `method` is always `GET` and `uri` is `/netav/message` (the counter is
  stripped), whatever the real request was. The header sends that same `uri`.
- The header lists `username`, `realm`, `nonce`, `uri`, `response`, `algorithm=MD5`,
  `cnonce`, `qop=auth` and `nc`.
- The `cnonce` is the MD5 of 16 random numbers.

The `Server` header of the tunnel replies is parsed as comma-separated `key=value` items:
`model`, `modeltype`, `generation`, `support`, `scaling`, `codec` and `id`. These are
stored for the plugin (`0x1aeb4`). Which values it requires is **[open]**.

### 5.3 RTSP **[static]**

The RTSP URL is `rtsp://<NetAV_Host>:<NetAV_Port>/<DSP path>`, and the User-Agent is
`LFX Streaming Client`. The requests are fixed format strings:

```
DESCRIBE %s RTSP/1.0\r\nCSeq: %d\r\nAccept: application/sdp\r\nUser-Agent: %s\r\n\r\n
SETUP %s/trackID=%d RTSP/1.0\r\nCSeq: %d\r\nTransport: RTP/AVP/TCP;unicast;interleaved=%d-%d\r\n[Session: %s\r\n]User-Agent: %s\r\n\r\n
PLAY %s RTSP/1.0\r\nCSeq: %d\r\nSession: %s\r\nRange: npt=0.000-\r\nUser-Agent: %s\r\n\r\n
TEARDOWN %strackID=%d RTSP/1.0\r\nCSeq: %d\r\nSession: %s\r\nUser-Agent: %s\r\n\r\n
```

The order is DESCRIBE, then SETUP for video (`interleaved=0-1`), SETUP for audio
(`interleaved=2-3`), then PLAY (`0x32fc`).

The reply parser (`0x5778`) has these rules:

- The status must be `200`; 400, 404, 405, 451, 455 and 500 map to errors.
- `CSeq` must equal the request's.
- DESCRIBE: the body (by `Content-Length`) is the SDP.
- SETUP: the first `Session` header value is kept and sent back verbatim. An
  `interleaved=a-b` in the reply's `Transport` replaces the requested channels.

### 5.4 The `DSP/` path: requested stream **[static]**

`0x3ef28` builds the path, for example:

```
DSP/vbr=850000.vmbr=850000.vfr=30.vw=352.vh=240.vfl=0x111.abr=48000.ambr=48000.asr=24000.afl=0x516.vtype=2.
```

| Key | Meaning | Value |
| --- | --- | --- |
| `vbr` | target video bit rate | 100, 70, 300, 500 or 850 kbit/s by quality setting (`500` with `vfl` bit 0x8 for "auto") |
| `vmbr` | maximum video bit rate | 850 kbit/s |
| `vfr`, `vw`, `vh` | frame rate and size | 30 fps at 352×240, or 25 fps at 352×288; halved size at 5 fps for the lowest setting |
| `vfl` | video flags | `0x111` (plus `0x1400` in one mode) |
| `abr`, `ambr`, `asr` | audio bit rate, maximum, sample rate | 48000, 48000, 24000 |
| `afl` | audio flags | `0x516` |
| `vtype` | | 2 (optional) |

The middleware parses the same path back into its session (`0x26e48`), so `vfl` and
`afl` also control the PSP's own behaviour. In particular, **bit 0x10 of `vfl` / `afl`
turns on decryption of that track** (section 5.6). Both defaults have it set.

### 5.5 SDP **[static]**

The SDP is parsed by `0xb490` and checked by `0xbb7c`:

- `v=0`.
- `s=` may carry `vw=`, `vh=` and `vfr=` (decimal). These set the video size and frame
  rate.
- `m=video <port> RTP/AVP <pt>` and `m=audio <port> RTP/AVP <pt>`.
- `a=rtpmap:<pt> <codec>/<clock>` for video. The codec must be `MP4V-ES` or `PSP-H264`.
  `LFX-H264` is recognised but fails the check.
- `a=rtpmap:<pt> mpeg4-generic/<rate>[/<channels>]` for audio. The rate must be
  8000–48000 and the channels 1 or 2.
- `a=fmtp:<video pt> … config=<hex>`: for MPEG-4, the VOL header. Width, height and frame
  rate are read from it (`0xdfd4`) and override `s=`. Audio `fmtp` is ignored.
- `a=control:trackID=<n>` per media. The defaults are audio 1 and video 2.
- Limits: width 32–352, height 32–288, frame rate 5–50.

### 5.6 RTP and frame encryption **[static]**

Media arrive interleaved on connection B as `$`, channel, 16-bit length, then the RTP
packet. Video uses channel 0 and audio channel 2 unless SETUP changed them. RTP must be
version 2; CSRCs and padding are handled.

- **Video** (`0x90e0`): payloads of consecutive packets are concatenated. The marker bit
  ends an access unit (an MPEG-4 VOP, or an H.264 access unit for `PSP-H264`).
  **[inferred]** For H.264 this is probably the Annex B byte stream split at arbitrary
  points rather than RFC 6184 NAL packets.
- **Audio** (`0x99c8`): RFC 3640 style. Each group is a 16-bit AU-headers-length (bits),
  a 16-bit AU header (13-bit size, 3-bit index), then the AU. This repeats while bytes
  remain, and every AU is a frame.

A frame may start with an optional 12-byte header:

| Bytes | Content |
| --- | --- |
| 0–3 | `F0 F0 F0 F0` (video), or `E0 E0 E0 E0` / `D0 D0 D0 D0` (audio) |
| 4–7 | payload length, u32 little-endian |
| 8–11 | unknown |

It counts only if the frame length is exactly 12 + the payload length (`0xa870`,
`0xaa30`).

**Encryption** (`0xa604`). If the track's flag bit 0x10 is set and the session key exists
(authenticated mode), the PSP decrypts part of each finished frame in place, with
AES-128-ECB:

- the range starts after the 12-byte header if there is one;
- it covers 128 bytes, or `length & ~15` when the payload is shorter than 128 bytes;
- the rest of the frame is clear.

**Session key** (`0x2ae0` → `0xf74c`): `MD5(nonce ‖ LFX_SHRD_KEY_1[53:85])`, as 16 raw
bytes. `nonce` is the digest nonce in force when the tunnel finished connecting (the last
`nextnonce`, if any). The second part is 32 hex digits of the PSP's shared key. So only
a base station that holds the shared key from registration can produce a stream the PSP
decodes.

### 5.7 LFX messages **[static]**

With session flag `0x1`, a second tunnel opens to `/lfxmsg` (`0x15868`). Messages in
either direction look like this:

```
LFX_MSG * RTSP/1.0\r\nCSeq: %d\r\nContent-Length: %d\r\n\r\ng=%s\r\nt=%d\r\nl=%u\r\nd=%s\r\n
```

`g` is a group name of at most 7 characters, `t` a type, `l` a length and `d` base64 data.
The PSP answers a base station's message with `RTSP/1.0 200 OK`,
`400 Bad Request` or `500 Internal Server Error`, plus `CSeq`. The message types (remote
control, status) are **[open]**.

## 6. Open questions

1. The letter case `sceNetEtherNtostr` gives `INFO_SERIAL_P` (PPSSPP's version uses lower case). A server only stores the value it receives, so this does not affect a server.
2. Which `Server` header values and LFX messages the plugin expects.
3. Whether `PSP-H264` frames are Annex B, and what bytes 8–11 of the frame header hold.
4. Everything above is static analysis. None of it has been checked against a PSP or a
   real base station.
