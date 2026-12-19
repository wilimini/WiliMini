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

4. The client requires `200`, checks the `Authentication-Info` header, and reads a
   chunked or `Content-Length` body. It decrypts the body with the same key and returns
   it to the caller.

**Encryption.** AES-128 in ECB mode (a Rijndael reference implementation, key schedule at
`0x24c08`; mode 0 = ECB and direction 0 = encrypt in `0x26aa8`). The plaintext is
zero-padded to a multiple of 16 bytes, with room for at least its NUL. The key is built
as follows:

```
key = 16 bytes of "Sony Location Fre"   (from "Sony Location Free TV")
strlcpy(key, password, 17)              (the password overwrites the start, then a NUL)
```

So a password of `1234` gives the key `"1234\0Location Fre"`[:16]. **[static]**

The PSP stores the result under `regist/00/` (`PASSWORD`, `ETHER_MAC_ADDR_B`,
`INFO_SERIAL_B`, `INFO_MODEL_B`, `REGISTRATION_VER`, `STATUS`) in `lfpsp.cfg` or
`reginfo.cfg`. The reply's field names are among the strings `ACCEPTABLE_MODEL`,
`STATUS`, `ETHER_MAC_ADDR_B`, `INFO_SERIAL_B`, `INFO_MODEL_B` and
`DOMAIN:PORT:PASSWORD:MODEL:SOFTVER:ID:`. **[open]**

A second, older registration path opens a plain TCP connection (`0x3abb8` → `0x3a1e0`).
**[open]**

## 5. Streaming **[open]**

From the strings and the parts read so far:

- **Tunnel.** `POST /netav/message<n>` with `User-Agent: LFX HTTP Tunnel Client 1;
  model=LF-PSP, modeltype=6, generation=3, support=1/2/3, codec=0/2`, `X-SessionCookie`,
  no-cache headers, chunked bodies, and digest authentication (`stale=true` handling,
  `nextnonce`).
- **Control.** RTSP over the tunnel to `rtsp://%s:%u/%s`, with `CSeq`, `Session` and
  `Transport: …interleaved=%hu-%hu`. The path carries the requested parameters, e.g.
  `DSP/vbr=850000.vmbr=0.vfr=30.vw=320.vh=240.vfl=0x115.abr=64000.ambr=0.asr=44100.afl=0x116.`
  (video bit rate, frame rate, width, height, flags; audio bit rate, sample rate, flags).
- **SDP.** `m=video %hu RTP/AVP %u` and `m=audio …`, `a=rtpmap`, `a=fmtp`,
  `a=control:trackID=%u`. Video codecs `MP4V-ES`, `LFX-H264` and `PSP-H264`; audio
  `mpeg4-generic` (AAC).
- **Media.** RTP interleaved in the RTSP stream (`$` framing), decoded by `sceMpeg`,
  `sceVideocodec` and `sceAudiocodec`.
- **Messages.** `LFX_MSG` requests to `/lfxmsg` with `CSeq`, for remote-control and
  status messages.
- **Session key.** After the stream connects, the middleware creates a second AES object
  keyed with 16 bytes from the session (`0x2dc4` → `0xf74c`, which hashes session fields
  with the routines at `0x1f0fc`/`0x1f068`/`0x1efb4`). What it encrypts is **[open]**.

## 6. Next steps

1. The digest realm and how `Authentication-Info` is verified (`0x1dab8`).
2. The registration reply's format, and how `PASSWORD` is derived from it, since that
   password authenticates the tunnel later.
3. The tunnel and RTSP sequence (`0x1a374`, the `/connect` path, `DSP/` URL), expected
   replies and SDP.
4. What the session AES key protects (RTP payloads or LFX messages).
5. A Python server: discovery responder, registration endpoint, tunnel + RTSP server,
   and an FFmpeg pipeline producing MPEG-4 SP or H.264 + AAC in RTP.
