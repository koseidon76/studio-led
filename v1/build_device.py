import json
import pathlib
import struct

boxes = []
lines = []


def add(name, text, x, y, ni, no, types=None, comment=False):
    b = dict(
        id=name,
        text=text,
        maxclass="comment" if comment else "newobj",
        numinlets=ni,
        numoutlets=no,
        patching_rect=[float(x), float(y), max(90.0, len(text) * 7.0), 22.0],
        fontsize=12.0,
    )
    if types:
        b["outlettype"] = types
    if comment:
        b.update(
            presentation=1,
            presentation_rect=[9.0, float(y), 220.0, 22.0],
            textcolor=[0.85, 0.89, 0.92, 1.0],
        )
    boxes.append({"box": b})


def wire(a, b, i=0, j=0):
    lines.append(dict(patchline=dict(source=[a, i], destination=[b, j])))


for i, t in enumerate(
    [
        "STUDIO LED   /   16 BAND",
        "Main stereo    •    FFT 4096",
        "Direct audio L + R",
        "Local stereo stream",
    ]
):
    add("lab" + str(i), t, 620, 12 + i * 30, 1, 0, comment=True)
add("src", "plugin~", 20, 20, 2, 2, ["signal", "signal"])
add("dst", "plugout~", 20, 110, 2, 2, ["signal", "signal"])
add("catch", "jit.catch~ 2 @mode 2 @framesize 4096", 210, 145, 2, 2, ["jit_matrix", ""])
add("start", "loadmess 1", 240, 20, 1, 1)
add("clock", "qmetro 50", 240, 60, 2, 1, ["bang"])
add("rate", "dspstate~", 475, 154, 1, 4, ["int", "float", "int", "int"])
add("r", "prepend /sr", 475, 210, 1, 1)
add("size", "loadmess maxpacketsize 32768", 460, 300, 1, 1)
add("udp", "udpsend 127.0.0.1 41365", 205, 390, 1, 0)
wire("start", "clock")
wire("clock", "catch")
wire("clock", "rate")
wire("rate", "r", 1)
wire("r", "udp")
wire("size", "udp")
for i, c in enumerate("LR"):
    wire("src", "dst", i, i)
    wire("src", "catch", i, i)
    add(
        c,
        "jit.spill @plane %d @listlength 4096" % i,
        10 + i * 280,
        230,
        1,
        2,
        ["list", ""],
    )
    add("p" + c, "prepend /" + c, 10 + i * 280, 275, 1, 1)
    wire("catch", c)
    wire(c, "p" + c)
    wire("p" + c, "udp")
patch = dict(
    fileversion=1,
    appversion=dict(major=8, minor=6, revision=0, architecture="x64", modernui=1),
    classnamespace="box",
    rect=[30.0, 80.0, 860.0, 480.0],
    openinpresentation=1,
    devicewidth=230.0,
    boxes=boxes,
    lines=lines,
    autosave=0,
    bgcolor=[0.08, 0.11, 0.14, 1.0],
)
data = json.dumps(dict(patcher=patch)).encode() + bytes(1)
pathlib.Path("Studio LED Link.amxd").write_bytes(
    struct.pack("<4sI4s4sII4sI", b"ampf", 4, b"aaaa", b"meta", 4, 0, b"ptch", len(data))
    + data
)
