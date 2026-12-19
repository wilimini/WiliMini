"""Host tests for the SiRF encoder, the driver model and the GPS emulator."""
import datetime as dt
import types
import unittest

import gps_emu
import sirf

UTC = dt.timezone.utc


class SirfTest(unittest.TestCase):
    def fix(self, **kw):
        base = dict(lat=-33.856784, lon=151.215297, alt=12.5, speed_kmh=54.0, course=180.25,
                    hdop=2.4, utc=dt.datetime(2026, 1, 2, 3, 4, 5, tzinfo=UTC),
                    satellites=sirf.default_constellation())
        base.update(kw)
        return sirf.Fix(**base)

    def test_frame_roundtrip_and_checksum(self):
        payload = bytes(range(200)) * 2
        f = sirf.frame(payload)
        self.assertEqual(f[:2], b'\xa0\xa2')
        self.assertEqual(f[-2:], b'\xb0\xb3')
        self.assertEqual(sirf.FrameParser().feed(b'\x00\xa0' + f), [payload])
        bad = bytearray(f)
        bad[10] ^= 1
        self.assertEqual(sirf.FrameParser().feed(bytes(bad)), [])

    def test_message_lengths(self):
        f = self.fix()
        self.assertEqual(len(sirf.msg2_measured_navigation(f)), 41)
        self.assertEqual(len(sirf.msg4_tracker_data(f)), 188)
        self.assertEqual(len(sirf.msg41_geodetic_navigation(f)), 91)

    def test_driver_decodes_fix(self):
        m = sirf.DriverModel()
        data = sirf.fix_frames(self.fix())
        for i in range(0, len(data), 64):
            m.feed(data[i:i + 64])
        p = m.position()
        self.assertEqual((p['mode'], p['quality']), (2, 1))
        self.assertEqual((p['year'], p['month'], p['day'], p['hour'], p['minute'], p['second']),
                         (2026, 1, 2, 3, 4, 5))
        self.assertAlmostEqual(p['lat'], -33.856784, places=6)
        self.assertAlmostEqual(p['lon'], 151.215297, places=6)
        self.assertAlmostEqual(p['alt'], 12.5)
        self.assertAlmostEqual(p['speed'], 54.0, places=1)
        self.assertAlmostEqual(p['course'], 180.25)
        self.assertAlmostEqual(p['hdop'], 2.4)
        sats = m.satellites()
        self.assertEqual(len(sats), 8)
        self.assertEqual(sats[0]['id'], 2)
        self.assertEqual(sats[0]['elev'], 62)
        self.assertTrue(sats[0]['used'])
        self.assertFalse(sats[-1]['used'])

    def test_dgps_quality(self):
        m = sirf.DriverModel()
        m.feed(sirf.fix_frames(self.fix(dgps=True)))
        self.assertEqual(m.position()['quality'], 2)

    def test_advance_moves_east(self):
        f = gps_emu.advance(self.fix(lat=0.0, lon=0.0, speed_kmh=3.6, course=90.0), 1000)
        self.assertAlmostEqual(f.lat, 0.0, places=6)
        self.assertAlmostEqual(f.lon, 1000 / 6371000 * 57.29577951, places=5)


class EmulatorTest(unittest.TestCase):
    def test_simulated_psp(self):
        args = types.SimpleNamespace(lat=48.858370, lon=2.294481, alt=35.0, speed=0.0, course=0.0,
                                     hdop=1.0, dgps=False, track=None, version=0x10, completion=None)
        self.assertEqual(gps_emu.self_test(args), 0)


if __name__ == '__main__':
    unittest.main()
