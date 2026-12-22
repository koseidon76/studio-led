import asyncio
import math
import struct
import time
from pathlib import Path

from PIL import Image, ImageDraw

config = Path(__file__).with_name("threshold.txt")


def threshold_value():
    try:
        value = float(config.read_text())
        if 0 < value <= 1:
            return value
    except (OSError, ValueError):
        pass
    return 0.765


def frame(levels):
    threshold = threshold_value()
    im = Image.new("RGB", (64, 16))
    pen = ImageDraw.Draw(im)
    for y, v in zip((1, 9), levels):
        edge = max(2, min(30, round(32 * threshold)))
        count = max(1, round(32 * v)) if v else 0
        count = max(edge + 1, count) if v >= threshold else min(count, edge)
        for i in range(count):
            c = (255, 205, 0) if i >= edge else (0, 205, 65)
            pen.rectangle((2 * i, y, 2 * i + 1, y + 5), fill=c)
    return im


class Levels(asyncio.DatagramProtocol):
    values = (0, 0)
    stamp = 0

    def __init__(self):

        self.until = [0, 0]
        self.held = [0, 0]
        self.limit = threshold_value()

    def display(self):
        now = time.monotonic()
        return tuple(
            max(v, self.held[i]) if now < self.until[i] else v
            for i, v in enumerate(self.values)
        )

    def datagram_received(self, data, addr):
        if len(data) == 8:
            v = struct.unpack("<ff", data)
            if all(math.isfinite(x) for x in v):
                self.values = tuple(min(1, max(0, x)) for x in v)
                self.stamp = time.monotonic()

            for i, v in enumerate(self.values):
                if v >= self.limit:
                    self.held[i] = (
                        max(v, self.held[i]) if self.stamp < self.until[i] else v
                    )
                    self.until[i] = self.stamp + 0.30
