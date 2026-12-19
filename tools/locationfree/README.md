# LocationFree base station for the PSP

`lf_server.py` makes a computer act as a LocationFree base station, so that a PSP running
the LocationFree Player (firmware 6.61) can find it and register with it. It is built from
the static analysis in
[`docs/locationfree-protocol-661.md`](../../docs/locationfree-protocol-661.md), sections 3
and 4.

**Status:** discovery and registration pass host tests against a simulated PSP that follows
the firmware's code. The server has not been tried with a real PSP. Streaming (section 5)
is not served yet, so after registering the PSP cannot play anything.

Python 3.8 or later and the `cryptography` package (`pip install cryptography`) are needed.

| File | Purpose |
| --- | --- |
| `lfproto.py` | Protocol pieces: discovery messages, digest, AES bodies, easy password, `REGISTME.ERD`, PSP identity. `psp_*` functions model the PSP side |
| `lf_server.py` | The base station: `serve`, `make-erd`, `easy-password` |
| `test_lf.py` | Host tests: `python3 -m unittest test_lf` (run in this directory) |

## Easy registration

```sh
python3 tools/locationfree/lf_server.py serve --mode registration
```

The server answers `SEARCH` broadcasts on UDP 7777 with a `NOTIFY` that says
`BaseStation_Mode: REGISTRATION`, and it serves `/lfx/registration` on TCP 7778
(`--port`). Put the computer on the same network as the PSP, then start easy registration
in the LocationFree Player. Allow UDP 7777 and the TCP port through the computer's firewall.

- Only one base station on the network may be in registration mode. If there are more,
  the PSP refuses.
- The PSP registers with the address the `NOTIFY` came from. The reply leaves through the
  interface that routes to the PSP, so normally nothing needs setting. Do not use `--bind`
  with a unicast address for this: on Linux such a socket does not receive broadcasts.
- The pairing code is the discovery `Nonce`, which is random unless you pass `--nonce`.
  No code is typed on the PSP.
- `--model` must end with `JP`, `US`, `TW`, `KR` or `EU`; the PSP stops otherwise. The
  default is `LFSERVER-JP`.

## Normal registration (`REGISTME.ERD`)

```sh
python3 tools/locationfree/lf_server.py make-erd --domain 192.168.1.10 --code 12345678
python3 tools/locationfree/lf_server.py serve --mode normal --code 12345678
```

Copy `REGISTME.ERD` to `ms0:/MSSONY/LF/REGISTER/REGISTME.ERD` (`ef0:` on a PSP Go). The
player reads the server's address, port and code from that file and needs no discovery.
`--domain` must be an address or name the PSP can reach; `--code` must match on both
commands.

## Registrations

Each registered PSP is saved to
`~/.local/state/wilimini-locationfree/registrations.json` (`--store`), with mode `0600`.
The file holds the PSP's MAC address and its `LFX_SHRD_KEY_1`, which the streaming login
needs later. Treat it as a secret and never commit it.

## What is not known yet

- How a real base station chooses its `REGISTRATION_VER`, `ALIAS` and `*_B` reply values.
  The server echoes the PSP's alias and version and makes up the base-station values.
- Whether a real base station rejects easy registration outside registration mode with
  `401` (this server) or with something else.
- `INFO_SERIAL_P` is stored exactly as the PSP sends it.
