#!/usr/bin/env python3
"""Regenerates main.json and the preview placeholder: python3 make_scene.py"""
import json
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).parent
ORANGE, DARK, LIGHT, GREY, WHITE = "#FF4C01", "#141414", "#F6F6F3", "#6B6B66", "#FFFFFF"
BOLD = "fonts/DejaVuSans-Bold.ttf"
ASCII = "".join(chr(c) for c in range(32, 127))
objects = []


def add(kind, x, y, w, h, parent=None, **extra):
    obj = {"type": kind, "x": x, "y": y, "w": w, "h": h}
    obj.update({"parent_name": parent} if parent else {"parent": -1})
    obj.update(extra)
    objects.append(obj)


def layer(name, hidden, color=None):
    extra = {"bg_color": color} if color else {}
    add("container", 0, 0, 480, 480, name=name, bind=name, bind_target="visible",
        hidden=hidden, **extra)


def label(parent, x, y, w, h, text, size, color, name=None, bold=False):
    extra = {"text": text, "font_size": size, "fg_color": color, "text_align": "center"}
    if bold:
        extra["font"] = BOLD
    if name:
        extra.update(name=name, bind=name, font_charset=ASCII, overflow="ellipsis")
    add("label", x, y, w, h, parent, **extra)


def button(parent, name, x, y, text, fill, w=170, h=64, fg=WHITE, **style):
    add("button", x, y, w, h, parent, name=name, callback=name, bg_color=fill, radius=h // 2, **style)
    label(name, 0, 0, w, h, text, 22, fg, bold=True)


def rows(name, parent, y, h):
    # A padded card behind the list keeps the first row off the top edge.
    add("container", 50, y, 380, h, parent, bg_color=WHITE, radius=12)
    add("list", 60, y + 12, 360, h - 18, parent, name=name, items=[" "] * 12, item_height=48,
        font_size=20, font_charset=ASCII, fg_color=DARK, bg_color=WHITE)


add("image", 0, 0, 480, 480, name="preview", bind="preview", image="preview.png", codec="lossless", canvas="push")
add("container", 112, 22, 256, 40, name="heading", bg_color=DARK, radius=20)
label("heading", 0, 0, 256, 40, "Wardrobe Spotter", 19, WHITE, bold=True)

layer("home", False)
button("home", "list_home", 62, 384, "List items", DARK)
button("home", "scan", 248, 384, "Scan", ORANGE)

layer("busy", True)
add("container", 90, 190, 300, 100, "busy", name="busy_card", bg_color=DARK, radius=16)
label("busy_card", 0, 18, 300, 36, "Checking clothing...", 22, WHITE, bold=True)
label("busy_card", 0, 58, 300, 26, "Photo is not saved", 17, "#BBBBBB")

layer("results", True, LIGHT)
label("results", 60, 34, 360, 40, "Found 0 items", 26, DARK, "results_title", True)
rows("result_rows", "results", 92, 240)
label("results", 60, 342, 360, 28, "Added to your list", 18, GREY, "results_note")
button("results", "list_results", 62, 384, "List items", DARK)
button("results", "done", 248, 384, "Done", ORANGE)

layer("session", True, LIGHT)
label("session", 90, 28, 300, 36, "Session list: 0", 24, DARK, "session_title", True)
label("session", 40, 72, 400, 24, "Nothing scanned yet", 16, GREY, "counts1")
label("session", 40, 98, 400, 24, " ", 16, GREY, "counts2")
rows("session_rows", "session", 130, 240)
button("session", "clear", 62, 384, "Clear", WHITE, fg=ORANGE, border_color=ORANGE,
       border_width=2)
button("session", "back", 248, 384, "Back", DARK)

layer("error", True, "#000000B0")
add("container", 50, 130, 380, 220, "error", name="error_card", bg_color=WHITE, radius=20)
label("error_card", 10, 20, 360, 36, "Error", 26, ORANGE, "error_title", True)
label("error_card", 10, 70, 360, 26, " ", 19, DARK, "error_line1")
label("error_card", 10, 98, 360, 26, " ", 19, DARK, "error_line2")
button("error_card", "dismiss", 120, 144, "OK", DARK, w=140, h=56)

scene = {"screen": "wardrobe", "w": 480, "h": 480, "screen_bg": "#000000",
         "font": "fonts/DejaVuSans.ttf", "default_font_size": 20, "swipe": False,
         "objects": objects}
(HERE / "main.json").write_text(json.dumps(scene, indent=2) + "\n")


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


row = b"\0" + bytes((48, 52, 58)) * 480
(HERE / "preview.png").write_bytes(
    b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 480, 480, 8, 2, 0, 0, 0))
    + chunk(b"IDAT", zlib.compress(row * 480)) + chunk(b"IEND", b""))
