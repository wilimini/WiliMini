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

## 4. Registration **[static]**

Registration pairs the PSP with a base station. There are two variants, distinguished by
the digest username:

- `lfx_registration`: the digest password is the code the user enters (`0x31958`).
- `lfx_easy_registration`: the password is derived from the entered code (`0x31868`,
  `0x367e4`). **[open]**

The HTTP client (`0xe6cc`) talks to `http://<host>[:port]/lfx/registration`:

1. `GET /lfx/registration` with `Connection: Keep-Alive`. The client requires a
   `401` reply carrying a `WWW-Authenticate: Digest …` challenge.
2. `POST /lfx/registration` with `Transfer-Encoding: chunked` and a digest
   `Authorization` header (username and password as above).
3. The request body is one chunk (`%x\r\n<data>\r\n0\r\n\r\n`) holding the PSP's details,
   encrypted:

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

4. The client requires `200`, checks the `Authentication-Info` header (section 5.2), and
   reads a chunked or `Content-Length` body. It decrypts the body with the same key and
   hands the plaintext to the registration store (`0x3751c`).

**Encryption.** AES-128 in ECB mode (a Rijndael reference implementation, key schedule at
`0x24c08`; mode 0 = ECB and direction 0 = encrypt in `0x26aa8`). The plaintext is
zero-padded to a multiple of 16 bytes, with room for at least its NUL. The key is built
as follows:

```
key = 16 bytes of "Sony Location Fre"   (from "Sony Location Free TV")
strlcpy(key, password, 17)              (the password overwrites the start, then a NUL)
```

So a password of `1234` gives the key `"1234\0Location Fre"`[:16]. **[static]**

**The PSP's identity.** The plugin sets the values the request carries through
`0xbe8`; each is a NUL-terminated string checked against its size:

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

**The reply** **[static]**. After decryption the body is `NAME: value` lines, split at
the first `:` with leading spaces removed (`0x35ed8`). It reads up to six known names
into fixed buffers (the size includes the NUL):

| Name | Size |
| --- | --- |
| `STATUS` | 2 |
| `REGISTRATION_VER` | 16 |
| `ALIAS` | 20 |
| `ETHER_MAC_ADDR_B` | 16 |
| `INFO_SERIAL_B` | 16 |
| `INFO_MODEL_B` | 16 |

These are written to `regist/00/…` in `regist.cfg`. The PSP writes `STATUS` as `2`
itself. `regist/00/PASSWORD` is filled elsewhere, apparently from the code the user
entered. **[inferred]**

**Easy registration** derives the password from the entered code (`0x31868`,
`0x367e4`). **[open]** A second, older registration path opens a plain TCP connection
(`0x3abb8` → `0x3a1e0`). **[open]**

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

1. Easy registration's password derivation, and the older TCP registration path.
2. Which `Server` header values and LFX messages the plugin expects.
3. Whether `PSP-H264` frames are Annex B, and what bytes 8–11 of the frame header hold.
4. Everything above is static analysis. None of it has been checked against a PSP or a
   real base station.
