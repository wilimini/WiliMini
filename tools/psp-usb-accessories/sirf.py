"""SiRF binary messages for emulating the PSP-290 GPS receiver.

Two halves:

* builders for the output messages the PSP's ``usbgps.prx`` consumes
  (2, 4, 11, 12, 41) and a frame parser for the commands it sends;
* ``DriverModel``, a Python model of how ``usbgps.prx`` (firmware 6.61)
  parses those messages into ``SceUsbGpsPositionData`` and
  ``SceUsbGpsSatelliteData``. Tests use it to check that what the emulator
  sends decodes to what was intended. It follows the code described in
  docs/psp-usb-accessories-661.md, section 4.

All multi-byte SiRF fields are big-endian.
"""
from __future__ import annotations

import datetime as _dt
import math
import struct
from dataclasses import dataclass, field

START = b'\xa0\xa2'
END = b'\xb0\xb3'
MAX_PAYLOAD = 0x3ff  # usbgps rejects frames whose length is >= 0x400

# Input (PSP -> receiver) message IDs the driver uses.
CMD_NAMES = {
    0x80: 'Initialize Data Source',
    0x8F: 'Static Navigation',
    0x92: 'Poll Almanac',
    0x93: 'Poll Ephemeris',
    0x95: 'Set Ephemeris',
    0x97: 'Set TricklePower Parameters',
    0xA6: 'Set Message Rate',
    0xA7: 'Set Low Power Acquisition Parameters',
}

GPS_EPOCH = _dt.datetime(1980, 1, 6, tzinfo=_dt.timezone.utc)
GPS_UTC_LEAP = 18  # GPS - UTC seconds since 2017


def checksum(payload: bytes) -> int:
    return sum(payload) & 0x7FFF


def frame(payload: bytes) -> bytes:
    if not 1 <= len(payload) <= MAX_PAYLOAD:
        raise ValueError('payload length %d out of range' % len(payload))
    return START + struct.pack('>H', len(payload)) + payload + struct.pack('>H', checksum(payload)) + END


class FrameParser:
    """Byte-at-a-time SiRF frame parser.

    It accepts what usbgps accepts (start and end markers, length below 0x400,
    valid checksum) and resynchronises on a repeated 0xA0. ``feed`` returns
    the list of complete, checksum-valid payloads.
    """

    def __init__(self) -> None:
        self.reset()

    def reset(self) -> None:
        self.state = 0
        self.sync = 0
        self.length = 0
        self.buf = bytearray()
        self.cks = 0
        self.end = 0

    def feed(self, data: bytes) -> list[bytes]:
        out = []
        for b in data:
            p = self._byte(b)
            if p is not None:
                out.append(p)
        return out

    def _byte(self, b: int):
        s = self.state
        if s == 0:
            self.sync = 0
            if b == 0xA0:
                self.sync = 0xA000
                self.state = 1
        elif s == 1:
            if b == 0xA2:
                self.sync |= b
                self.state = 2
            elif b != 0xA0:
                self.state = 0
        elif s == 2:
            self.length = b << 8
            self.state = 3
        elif s == 3:
            self.length |= b
            self.buf = bytearray()
            self.state = 4
            if self.length == 0:
                self.state = 5
        elif s == 4:
            if len(self.buf) < MAX_PAYLOAD:
                self.buf.append(b)
            if len(self.buf) >= self.length:
                self.state = 5
        elif s == 5:
            self.cks = b << 8
            self.state = 6
        elif s == 6:
            self.cks |= b
            self.state = 7
        elif s == 7:
            self.end = b << 8
            self.state = 8
        elif s == 8:
            self.end |= b
            self.state = 0
            if (self.sync == 0xA0A2 and self.end == 0xB0B3 and self.length < 0x400
                    and len(self.buf) == self.length and checksum(self.buf) == self.cks):
                return bytes(self.buf)
        return None


# ---------------------------------------------------------------- geometry

_A = 6378137.0
_F = 1 / 298.257223563
_E2 = _F * (2 - _F)


def lla_to_ecef(lat: float, lon: float, alt: float) -> tuple[float, float, float]:
    la, lo = math.radians(lat), math.radians(lon)
    n = _A / math.sqrt(1 - _E2 * math.sin(la) ** 2)
    return ((n + alt) * math.cos(la) * math.cos(lo),
            (n + alt) * math.cos(la) * math.sin(lo),
            (n * (1 - _E2) + alt) * math.sin(la))


def enu_velocity_to_ecef(lat: float, lon: float, east: float, north: float, up: float):
    la, lo = math.radians(lat), math.radians(lon)
    sl, cl, so, co = math.sin(la), math.cos(la), math.sin(lo), math.cos(lo)
    return (-so * east - sl * co * north + cl * co * up,
            co * east - sl * so * north + cl * so * up,
            cl * north + sl * up)


# ---------------------------------------------------------------- state

@dataclass
class Satellite:
    prn: int
    elevation: float  # degrees
    azimuth: float    # degrees
    cn0: int          # dB-Hz
    used: bool = True


@dataclass
class Fix:
    lat: float
    lon: float
    alt: float = 0.0          # metres above mean sea level
    speed_kmh: float = 0.0
    course: float = 0.0       # degrees from true north
    hdop: float = 1.0
    utc: _dt.datetime = field(default_factory=lambda: _dt.datetime.now(_dt.timezone.utc))
    dgps: bool = False
    satellites: list[Satellite] = field(default_factory=list)

    def gps_time(self) -> tuple[int, float]:
        """GPS week and time of week in seconds."""
        t = (self.utc - GPS_EPOCH).total_seconds() + GPS_UTC_LEAP
        week = int(t // 604800)
        return week, t - week * 604800


def default_constellation() -> list[Satellite]:
    sky = [(2, 62, 40, 45), (5, 35, 120, 41), (12, 20, 200, 38), (15, 74, 300, 47),
           (18, 15, 330, 34), (24, 48, 80, 43), (25, 28, 250, 39), (29, 10, 160, 31)]
    return [Satellite(p, e, a, c, used=e >= 15) for p, e, a, c in sky]


def _clip(v: float, lo: int, hi: int) -> int:
    return max(lo, min(hi, int(round(v))))


# ---------------------------------------------------------------- builders

def msg2_measured_navigation(fix: Fix) -> bytes:
    """Message 2 (41-byte payload). The driver reads mode 1 and the PRN list."""
    x, y, z = lla_to_ecef(fix.lat, fix.lon, fix.alt)
    v = fix.speed_kmh / 3.6
    vx, vy, vz = enu_velocity_to_ecef(fix.lat, fix.lon, v * math.sin(math.radians(fix.course)),
                                      v * math.cos(math.radians(fix.course)), 0.0)
    used = [s.prn for s in fix.satellites if s.used][:12]
    mode1 = 4 | (0x80 if fix.dgps else 0)  # PMODE 4: more than 3 SVs, KF solution
    week, tow = fix.gps_time()
    p = struct.pack('>BiiihhhBBBHIB', 2, round(x), round(y), round(z),
                    _clip(vx * 8, -32768, 32767), _clip(vy * 8, -32768, 32767), _clip(vz * 8, -32768, 32767),
                    mode1, _clip(fix.hdop * 5, 0, 255), 0, week & 0x3FF, int(tow * 100), len(used))
    p += bytes(used + [0] * (12 - len(used)))
    assert len(p) == 41
    return p


def msg4_tracker_data(fix: Fix) -> bytes:
    """Message 4 (188-byte payload): 12 channels of SV id, azimuth, elevation, C/N0."""
    week, tow = fix.gps_time()
    p = struct.pack('>BhIB', 4, week & 0x3FF, int(tow * 100), 12)
    for i in range(12):
        if i < len(fix.satellites):
            s = fix.satellites[i]
            p += struct.pack('>BBBH', s.prn, _clip(s.azimuth * 2 / 3, 0, 255),
                             _clip(s.elevation * 2, 0, 255), 0xBF if s.used else 0x3F)
            p += bytes([_clip(s.cn0, 0, 99)] * 10)
        else:
            p += bytes(15)
    assert len(p) == 188
    return p


def msg41_geodetic_navigation(fix: Fix) -> bytes:
    """Message 41 (91-byte payload): the source of the PSP's position, time, speed and course."""
    week, tow = fix.gps_time()
    u = fix.utc
    used = [s.prn for s in fix.satellites if s.used]
    sat_mask = 0
    for prn in used:
        if 1 <= prn <= 32:
            sat_mask |= 1 << (prn - 1)
    p = struct.pack('>BHHHIHBBBBHI', 41, 0, 4, week, int(tow * 1000), u.year, u.month, u.day,
                    u.hour, u.minute, u.second * 1000 + u.microsecond // 1000, sat_mask)
    p += struct.pack('>iiiiB', round(fix.lat * 1e7), round(fix.lon * 1e7),
                     round(fix.alt * 100), round(fix.alt * 100), 21)
    p += struct.pack('>HHhhh', _clip(fix.speed_kmh / 3.6 * 100, 0, 65535),
                     _clip((fix.course % 360) * 100, 0, 35999), 0, 0, 0)
    p += struct.pack('>IIIHiIiIIHH', 500, 800, 0, 10, 0, 0, 0, 0, 0, 0, 0)
    p += struct.pack('>BBB', min(len(used), 255), _clip(fix.hdop * 5, 0, 255), 0)
    assert len(p) == 91, len(p)
    return p


def msg11_ack(cmd: int) -> bytes:
    return bytes([11, cmd & 0xFF])


def msg12_nack(cmd: int) -> bytes:
    return bytes([12, cmd & 0xFF])


def fix_frames(fix: Fix) -> bytes:
    """One second of receiver output, in the order a SiRF receiver emits it."""
    return (frame(msg2_measured_navigation(fix)) + frame(msg4_tracker_data(fix))
            + frame(msg41_geodetic_navigation(fix)))


# ---------------------------------------------------------------- driver model

def _be(b: bytes, o: int, n: int, signed: bool = False) -> int:
    return int.from_bytes(b[o:o + n], 'big', signed=signed)


class DriverModel:
    """What ``usbgps.prx`` 6.61 keeps from each message and returns from sceUsbGpsGetData."""

    def __init__(self) -> None:
        self.parser = FrameParser()
        self.geo = None      # from message 41
        self.mode1 = 0       # from message 2
        self.used = []       # PRNs from message 2
        self.channels = []   # (svid, elev, az, snr) from message 4
        self.acks = []       # (msg id, command) for messages 11/12

    def feed(self, data: bytes) -> None:
        for p in self.parser.feed(data):
            mid, n = p[0], len(p)
            if mid == 41 and n == 91:
                self.geo = dict(
                    year=_be(p, 11, 2), month=p[13], day=p[14], hour=p[15], minute=p[16],
                    second=_be(p, 17, 2) // 1000,
                    lat=_be(p, 23, 4, True) / 1e7, lon=_be(p, 27, 4, True) / 1e7,
                    alt=_be(p, 35, 4, True) / 100.0,
                    speed=_be(p, 40, 2) * 36 / 1000.0, course=_be(p, 42, 2) / 100.0,
                    nsv=p[88], hdop=p[89] / 5.0)
            elif mid == 2 and n == 41:
                self.mode1 = p[19]
                self.used = list(p[29:29 + min(p[28], 12)])
            elif mid == 4 and n == 188:
                self.channels = []
                for i in range(p[7]):
                    c = p[8 + 15 * i:8 + 15 * (i + 1)]
                    self.channels.append((c[0], c[2] >> 1, (c[1] * 3) >> 1, c[5]))
            elif mid in (11, 12) and n >= 2:
                self.acks.append((mid, p[1]))

    def position(self) -> dict:
        pm = self.mode1 & 7
        mode = 2 if pm in (4, 6) else (1 if 1 <= pm <= 5 else 0)
        out = {'mode': mode, 'quality': 0}
        g = self.geo or {}
        out.update({k: g.get(k) for k in ('year', 'month', 'day', 'hour', 'minute', 'second', 'hdop')})
        if mode:
            out['quality'] = 2 if self.mode1 & 0x80 else 1
            out.update({k: g.get(k) for k in ('lat', 'lon', 'alt', 'speed', 'course')})
        return out

    def satellites(self) -> list[dict]:
        return [{'id': sv, 'elev': el, 'azimuth': az, 'snr': snr, 'used': sv in self.used}
                for sv, el, az, snr in self.channels if sv]
