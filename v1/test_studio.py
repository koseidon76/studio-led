import struct
import unittest
import zlib
from unittest.mock import patch

import numpy as np

from meter12 import Levels
from studio import Display, packet


def feed(d, hz):
    wave = np.sin(2 * np.pi * hz * np.arange(4096) / 48000)
    for channel, sign in [(b"/L", 1), (b"/R", -1)]:
        d.a.datagram_received(
            channel
            + b"\0\0,"
            + b"f" * 4096
            + b"\0" * 3
            + (sign * wave).astype(">f4").tobytes(),
            None,
        )


class Tests(unittest.TestCase):
    def test_fft_opposite_phase(self):
        for hz, index in [(45, 1), (120, 3), (1000, 8), (10000, 14)]:
            d = Display()
            feed(d, hz)
            self.assertEqual(d.a.bands(16).argmax(), index)

    def test_modes(self):
        d = Display()
        feed(d, 1000)
        for i in [1, 2, 3]:
            im = d.draw(i, 0)
            self.assertEqual(im.size, (64, 16))
            self.assertIsNotNone(im.getbbox())
            p = packet(im)
            self.assertEqual(
                struct.unpack("<HBxxIIxB", p[:15]),
                (len(p), 2, len(p) - 15, zlib.crc32(p[15:]), 101),
            )
        self.assertIsNone(d.draw(4, 0).getbbox())

    def test_stereo_hold(self):
        m = Levels()
        m.limit = 0.765
        with patch("meter12.time.monotonic") as t:
            for now, x in [(1, 0.8), (1.2, 0), (1.31, 0)]:
                t.return_value = now
                m.datagram_received(struct.pack("<ff", x, 0), None)
                self.assertEqual(m.display()[0] > 0.765, now < 1.3)
                self.assertEqual(m.display()[1], 0)
