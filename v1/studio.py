import asyncio
import io
import json
import os
import struct
import sys
import threading
import time
import tkinter as tk
import zlib
from pathlib import Path
from tkinter import messagebox

import numpy as np
from PIL import Image, ImageDraw, ImageTk

import meter12 as meter

ROOT = Path(__file__).resolve().parent
PREF = ROOT / "studio.json"
LOG = ROOT / "studio.log"
from bleak import BleakClient, BleakScanner

ADDRESS = os.getenv("STUDIO_LED_ADDRESS", "").strip()
NAMES = ["Meter12", "Spectrum16", "Vintage Amber", "Vintage Ice", "Standby"]
COLORS = ["#94efa7", "#edff79", "#ffba62", "#72e9f4", "#c5c6ce"]
clock = time.monotonic


def log(msg):
    with LOG.open("a", encoding="utf8") as f:
        print(time.strftime("%H:%M:%S"), msg, file=f)


class Audio(asyncio.DatagramProtocol):
    def __init__(self):
        self.rate = 48000
        self.window = np.hanning(4096)
        self.data = {}
        self.stamp = 0
        self.spec = np.zeros(2049)

    def datagram_received(self, p, addr):
        if p[:4] == b"/sr\0" and len(p) == 12:
            f = struct.unpack(">f" if p[5] == 102 else ">i", p[-4:])[0]
            if 32000 <= f <= 384000:
                self.rate = int(f)
        elif len(p) == 20488 and p[:2] in (b"/L", b"/R"):
            x = np.frombuffer(p, dtype=">f4", count=4096, offset=4104)
            if not np.isfinite(x).all():
                return
            self.data[p[:2]] = abs(np.fft.rfft(x * self.window)) ** 2
            if len(self.data) == 2:
                self.spec = (self.data[b"/L"] + self.data[b"/R"]) * (
                    0.5 * 4 / (self.window.sum() ** 2 * 1.5)
                )
                self.data.clear()
                self.stamp = clock()

    def bands(self, n):
        edges = np.geomspace(25, 19600, n + 1)
        ix = np.maximum(1, np.rint(edges * 4096 / self.rate).astype(int))
        energy = np.array(
            [self.spec[a : max(a + 1, b)].sum() for a, b in zip(ix, ix[1:])]
        )
        return 10 * np.log10(energy + 1e-14)


class Display:
    def __init__(self):
        self.a = Audio()
        self.m = meter.Levels()
        self.last = clock()
        self.n = 0

    def draw(self, mode, gain):
        now = clock()
        dt = now - self.last
        self.last = now
        im = Image.new("RGB", (64, 16))
        if mode == 4:
            return im
        if mode == 0:
            if now - self.m.stamp < 1:
                return meter.frame(self.m.display())
            return im
        n = 32 if mode == 2 else 16
        if self.n != n:
            self.n = n
            self.bar = np.zeros(n)
            self.peak = np.zeros(n)
            self.expiry = np.zeros(n)
        target = (
            np.clip((self.a.bands(n) + 54 + gain) / 3, 0, 16)
            if now - self.a.stamp < 0.35
            else np.zeros(n)
        )
        self.bar = np.maximum(target, self.bar - dt * 29)
        self.peak = np.maximum(0, self.peak - np.where(now > self.expiry, dt * 13, 0))
        renew = (target >= self.peak) & (target > 0)
        self.expiry[renew] = now + 0.50
        self.peak = np.maximum(self.peak, target)
        pen = ImageDraw.Draw(im)
        width = 64 // n
        for i in range(n):
            x = i * width
            h = round(self.bar[i])
            peak = round(self.peak[i])
            for j in range(h):
                if mode == 1:
                    c = (
                        (8, 214, 78)
                        if j < 10
                        else (255, 190, 0)
                        if j < 13
                        else (255, 36, 6)
                    )
                elif mode == 2:
                    c = (255, 80 + j * 6, 5)
                else:
                    c = (6, 155 + j * 6, 214)
                pen.line((x, 15 - j, x + width - 2, 15 - j), fill=c)
            if peak > h:
                pen.line(
                    (x, 16 - peak, x + width - 2, 16 - peak),
                    fill=[None, (238, 255, 140), (255, 234, 80), (220, 255, 255)][mode],
                )
        return im


def packet(im):
    stream = io.BytesIO()
    im.save(stream, "PNG")
    p = stream.getvalue()
    return struct.pack("<HBxxIIxB", 15 + len(p), 2, len(p), zlib.crc32(p), 101) + p


class Studio:
    def __init__(self):
        try:
            prefs = json.loads(PREF.read_text())
        except Exception:
            prefs = {}
        self.mode = prefs.get("mode", 1)
        self.gain = prefs.get("gain", 0)
        self.bright = prefs.get("bright", 65)
        self.image = Image.new("RGB", (64, 16))
        self.ble = "Scanning"
        self.info = "Starting"
        self.stop = False
        self.frames = 0
        self.error = ""

    def save(self):
        PREF.write_text(
            json.dumps(dict(mode=self.mode, gain=self.gain, bright=self.bright))
        )

    async def panel(self):
        while not self.stop:
            self.ble = "Scanning"
            try:
                if ADDRESS:
                    d = await BleakScanner.find_device_by_address(ADDRESS, timeout=5)
                else:
                    candidates = [
                        dev
                        for dev in await BleakScanner.discover(timeout=5)
                        if (dev.name or "").upper().startswith("LED_BLE_")
                    ]
                    if len(candidates) > 1:
                        self.ble = "Multiple panels • see README"
                        await asyncio.sleep(5)
                        continue
                    d = candidates[0] if candidates else None
                if not d:
                    self.ble = "Panel not found"
                    await asyncio.sleep(2)
                    continue
                async with BleakClient(d, timeout=9) as client:
                    suffix = "-0000-1000-8000-00805f9b34fb"
                    w = client.services.get_characteristic("0000fa02" + suffix)
                    ack = asyncio.Event()
                    expected = None

                    def receive(_, p):
                        if p[2:4] == expected:
                            ack.set()

                    await client.start_notify("0000fa03" + suffix, receive)
                    size = min(509, w.max_write_without_response_size)

                    async def send(p):
                        nonlocal expected
                        expected = p[2:4]
                        ack.clear()
                        for i in range(0, len(p), size):
                            await client.write_gatt_char(
                                w, p[i : i + size], response=False
                            )
                        await asyncio.wait_for(ack.wait(), 1.5)

                    for h in ("080001800e063200", "04000580"):
                        await send(bytes.fromhex(h))
                    self.ble = "Connected"
                    log("Bluetooth OK")
                    prev = None
                    lastmode = None
                    while client.is_connected and not self.stop:
                        mode = self.mode
                        p = packet(self.image)
                        if p != prev:
                            await send(p)
                            self.frames += 1
                            prev = p
                            if mode != lastmode:
                                log("ACK " + NAMES[mode])
                                lastmode = mode
                        await asyncio.sleep(0.025)
                    if self.stop and client.is_connected:
                        await send(packet(Image.new("RGB", (64, 16))))
            except Exception as e:
                self.ble = "Reconnecting"
                log(repr(e))
                await asyncio.sleep(2)

    async def run(self):
        loop = asyncio.get_running_loop()
        display = Display()
        try:
            t, _ = await loop.create_datagram_endpoint(
                lambda: display.m, local_addr=("127.0.0.1", 41364)
            )
            u, _ = await loop.create_datagram_endpoint(
                lambda: display.a, local_addr=("127.0.0.1", 41365)
            )
        except OSError:
            self.error = "Close Meter12 or the other copy of Studio LED and try again."
            return
        task = asyncio.create_task(self.panel())
        prev = ""
        report = clock()
        while not self.stop:
            now = clock()
            self.image = display.draw(self.mode, self.gain).point(
                [round(i * self.bright / 100) for i in range(256)] * 3
            )
            if self.mode == 4:
                self.info = "Display off"
            elif self.mode == 0:
                self.info = (
                    "ActionVU   /   Main L + R"
                    if now - display.m.stamp < 1
                    else "Waiting for ActionVU"
                )
            elif now - display.a.stamp < 0.5:
                self.info = (
                    f"Main   /   {display.a.rate / 1000:g} kHz   /   {display.n} bands"
                )
            else:
                self.info = "Add Studio LED Link to Main"
            if prev != self.info:
                log(self.info)
                prev = self.info
            if now - report > 10:
                log(
                    f"Confirmed frames {self.frames}, signal {self.image.getbbox() is not None}"
                )
                report = now
            await asyncio.sleep(0.026)
        t.close()
        u.close()
        try:
            await asyncio.wait_for(task, 2)
        except asyncio.TimeoutError:
            pass

    def worker(self):
        try:
            asyncio.run(self.run())
        except Exception as e:
            import traceback

            log(traceback.format_exc())
            self.error = str(e)


def scan():
    async def devices():
        for dev in await BleakScanner.discover(timeout=6):
            if (dev.name or "").upper().startswith("LED_BLE_"):
                print(dev.name, dev.address)

    asyncio.run(devices())


def gui():
    root = tk.Tk()
    root.title("Studio LED")
    root.resizable(False, False)
    bg = "#15191e"
    fg = "#f3f5ef"
    gray = "#a5b0bc"
    root.configure(background=bg, padx=22, pady=18)
    app = Studio()
    LOG.write_text("")

    def label(parent, text, color=fg, size=10, bold=False):
        return tk.Label(
            parent,
            text=text,
            fg=color,
            bg=bg,
            font=("Segoe UI", size, "bold" if bold else "normal"),
        )

    top = tk.Frame(root, bg=bg)
    top.pack(fill="x")
    label(top, "Studio LED", fg, 19, True).pack(side="left")
    status = label(top, "", gray)
    status.pack(side="right")
    detail = label(root, "", gray)
    detail.pack(anchor="w", pady=(0, 12))
    preview = tk.Label(root, bg="#080b0f", borderwidth=0, padx=0, pady=0)
    preview.pack()
    axis = label(root, "", gray, 9)
    axis.pack(fill="x", pady=(5, 13))
    buttons = []
    row = tk.Frame(root, bg=bg)
    row.pack(fill="x")

    def select(i):
        app.mode = i
        for j, b in enumerate(buttons):
            b.configure(bg=COLORS[j] if j == i else "#293039", fg=bg if j == i else fg)
        axis.configure(
            text=[
                "L   /   R       •       Approximate threshold −12 dBFS",
                "31 Hz              100              400              1.6k              6.3k              16k",
                "31 Hz              100              400              1.6k              6.3k              16k",
                "31 Hz              100              400              1.6k              6.3k              16k",
                "Standby",
            ][i]
        )
        app.save()

    for i, name in enumerate(NAMES):
        b = tk.Button(
            row,
            text=f"{i + 1}   {name}",
            font=("Segoe UI", 9, "bold"),
            relief="flat",
            bd=0,
            padx=9,
            pady=10,
            cursor="hand2",
            activebackground=COLORS[i],
            command=lambda j=i: select(j),
        )
        b.pack(side="left", expand=True, fill="x", padx=2)
        buttons.append(b)
        root.bind(str(i + 1), lambda e, j=i: select(j))
    select(app.mode)
    controls = tk.Frame(root, bg=bg)
    controls.pack(fill="x", pady=(18, 2))

    def slider(name, title, lo, hi, unit):
        f = tk.Frame(controls, bg=bg)
        f.pack(side="left", expand=True, fill="x", padx=6)
        caption = label(f, "", fg, 10, True)
        caption.pack(anchor="w")

        def change(v):
            setattr(app, name, int(v))
            caption.configure(text=f"{title}    {v} {unit}")

        scale = tk.Scale(
            f,
            from_=lo,
            to=hi,
            bg=bg,
            fg=fg,
            troughcolor="#374450",
            activebackground="#b3ecbf",
            highlightthickness=0,
            bd=0,
            orient="horizontal",
            showvalue=False,
            command=change,
        )
        scale.set(getattr(app, name))
        change(scale.get())
        scale.pack(fill="x")
        scale.bind("<ButtonRelease-1>", lambda e: app.save())

    slider("bright", "LED brightness", 5, 100, "%")
    slider("gain", "Spectrum gain", -18, 18, "dB")
    label(
        root,
        "Keys 1–5 while this window is active    •    Standby keeps Bluetooth connected",
        gray,
        9,
    ).pack(anchor="w", pady=(10, 0))
    thread = threading.Thread(target=app.worker, daemon=True)
    thread.start()

    def close():
        app.save()
        app.stop = True
        root.withdraw()
        thread.join(timeout=2.3)
        root.destroy()

    root.protocol("WM_DELETE_WINDOW", close)
    grid = Image.new("RGB", (640, 160), "#080b0f")
    pen = ImageDraw.Draw(grid)
    for x in range(64):
        for y in range(16):
            pen.rectangle(
                (x * 10 + 1, y * 10 + 1, x * 10 + 8, y * 10 + 8), fill="#172026"
            )

    def tick():
        if app.error:
            messagebox.showerror("Studio LED", app.error)
            close()
            return
        status.configure(
            text="●  " + app.ble, fg="#8ef3b3" if app.ble == "Connected" else "#ffc978"
        )
        detail.configure(text=app.info)
        im = grid.copy()
        p = ImageDraw.Draw(im)
        for i, c in enumerate(np.asarray(app.image).reshape(-1, 3).tolist()):
            if any(c):
                x, y = i % 64 * 10, i // 64 * 10
                p.rectangle((x + 1, y + 1, x + 8, y + 8), fill=tuple(c))
        preview.image = ImageTk.PhotoImage(im)
        preview.configure(image=preview.image)
        root.after(60, tick)

    tick()
    root.mainloop()


if __name__ == "__main__":
    if "--scan" in sys.argv:
        scan()
    else:
        gui()
