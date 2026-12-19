"""Host tests for the camera emulator's frame format and the usbcam assembler model."""
import struct
import types
import unittest

import cam_emu


def fake_jpeg(n):
    return b'\xff\xd8' + bytes([0x11]) * (n - 4) + b'\xff\xd9'


class FrameTest(unittest.TestCase):
    def test_wrap_declares_total_and_keeps_jpeg(self):
        f = cam_emu.wrap_frame(fake_jpeg(5000))
        self.assertEqual(f[:6], b'\xff\xd8\xff\xfe\x00\x06')
        self.assertEqual(struct.unpack_from('<I', f, 6)[0], len(f))
        self.assertEqual(f[10:], fake_jpeg(5000)[2:])

    def test_exact_multiple_is_padded(self):
        f = cam_emu.wrap_frame(fake_jpeg(896 * 3 - 8))
        self.assertNotEqual(len(f) % 896, 0)
        self.assertEqual(struct.unpack_from('<I', f, 6)[0], len(f))

    def test_model_assembles_back_to_back_frames(self):
        psp = cam_emu.SimulatedPsp()
        for n in (100, 896 - 8, 896 * 2 - 8, 3000, 896 * 3 - 8):
            psp.write_video(cam_emu.wrap_frame(fake_jpeg(n)))
        self.assertEqual(len(psp.frames), 5)

    def test_model_rejects_frame_without_size_comment(self):
        psp = cam_emu.SimulatedPsp()
        psp.write_video(fake_jpeg(2000))
        psp.write_video(cam_emu.wrap_frame(fake_jpeg(2000)))
        self.assertEqual(len(psp.frames), 1)

    def test_split_jpegs(self):
        buf = bytearray(b'junk' + fake_jpeg(50) + fake_jpeg(60) + b'\xff\xd8partial')
        self.assertEqual([len(j) for j in cam_emu.split_jpegs(buf)], [50, 60])
        self.assertEqual(bytes(buf), b'\xff\xd8partial')

    def test_parse_start(self):
        block = bytearray(32)
        block[1], block[2] = 2, 4
        struct.pack_into('<I', block, 0x1A, 20000)
        m = cam_emu.parse_start(bytes(block))
        self.assertEqual((m['size'], m['fps'], m['max_frame']), ((640, 480), 15, 20000))


class EmulatorTest(unittest.TestCase):
    def test_simulated_psp_with_ffmpeg(self):
        self.assertEqual(cam_emu.self_test(types.SimpleNamespace(quality=6)), 0)


if __name__ == '__main__':
    unittest.main()
