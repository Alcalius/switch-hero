#!/usr/bin/env python3
"""Convert Rock Band 3 custom songs (CON/LIVE packages, "*_rb3con") into
Clone Hero song folders that Switch Hero can play.

    python3 tools/rb3con_to_ch.py OUT_DIR PACKAGE [PACKAGE ...]

Needs Pillow and ffmpeg (with libopus). For each package it writes
OUT_DIR/"Artist - Title (Charter)"/ with notes.mid, song.ini, album.png and
one .opus per instrument (song, guitar, bass, drums, vocals, keys).

Only unencrypted audio can be converted: customs made with Magma/C3 are fine;
official Rock Band DLC and some customs ship encrypted audio; those are skipped.
A package with several songs (a pack) gives one folder per song.
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import unicodedata
from pathlib import Path

from PIL import Image


# ------------------------------------------------------------------ STFS
class Stfs:
    """Just enough of the Xbox 360 STFS container to list and read files."""

    def __init__(self, data: bytes):
        if data[:4] not in (b"CON ", b"LIVE", b"PIRS"):
            raise ValueError("not a CON/LIVE package")
        self.d = data
        header = struct.unpack(">I", data[0x340:0x344])[0]
        vd = 0x379
        ft_count = struct.unpack("<H", data[vd + 3:vd + 5])[0]
        ft_block = int.from_bytes(data[vd + 5:vd + 8], "little")
        self.base = (header + 0xFFF) & 0xF000
        self.shift = 0 if (self.base >> 12) == 0xB else 1
        table = b"".join(self.block(ft_block + i) for i in range(ft_count))
        self.entries = []
        for i in range(0, len(table), 0x40):
            e = table[i:i + 0x40]
            if e[0] == 0:
                break
            flags = e[0x28]
            self.entries.append({
                "name": e[:flags & 0x3F].decode("latin1"),
                "dir": bool(flags & 0x80),
                "contiguous": bool(flags & 0x40),
                "blocks": int.from_bytes(e[0x29:0x2C], "little"),
                "start": int.from_bytes(e[0x2F:0x32], "little"),
                "parent": struct.unpack(">h", e[0x32:0x34])[0],
                "size": struct.unpack(">I", e[0x34:0x38])[0],
            })

    def computed(self, n):
        s = self.shift
        r = (((n + 0xAA) // 0xAA) << s) + n
        if n < 0xAA:
            return r
        if n < 0x70E4:
            return r + (((n + 0x70E4) // 0x70E4) << s)
        return (1 << s) + r + (((n + 0x70E4) // 0x70E4) << s)

    def block(self, n):
        o = self.base + (self.computed(n) << 12)
        return self.d[o:o + 0x1000]

    def next_block(self, n):
        step = 0xAB if self.shift == 0 else 0xAC
        if n < 0xAA:
            num = 0
        else:
            num = (n // 0xAA) * step + (((n // 0x70E4) + 1) << self.shift)
            if n // 0x70E4:
                num += 1 << self.shift
        o = self.base + (num << 12) + (n % 0xAA) * 0x18
        return int.from_bytes(self.d[o + 0x15:o + 0x18], "big")

    def path(self, i):
        e = self.entries[i]
        return e["name"] if e["parent"] == -1 else self.path(e["parent"]) + "/" + e["name"]

    def files(self):
        return {self.path(i): i for i, e in enumerate(self.entries) if not e["dir"]}

    def read(self, i):
        e = self.entries[i]
        out, b = bytearray(), e["start"]
        for _ in range(e["blocks"]):
            out += self.block(b)
            b = b + 1 if e["contiguous"] else self.next_block(b)
        return bytes(out[:e["size"]])


# ------------------------------------------------------------------ songs.dta
def parse_dta(text):
    """A DTA file as nested Python lists of strings and numbers."""
    tokens = re.findall(r'"(?:[^"]*)"|\'(?:[^\']*)\'|;[^\n]*|[()]|[^\s()]+', text)
    stack = [[]]
    for t in tokens:
        if t.startswith(";"):
            continue
        if t == "(":
            stack.append([])
        elif t == ")":
            if len(stack) > 1:
                done = stack.pop()
                stack[-1].append(done)
        else:
            if t[0] in "\"'":
                t = t[1:-1]
            else:
                try:
                    t = float(t) if "." in t else int(t)
                except ValueError:
                    pass
            stack[-1].append(t)
    return stack[0]


def field(node, key):
    for x in node:
        if isinstance(x, list) and x and x[0] == key:
            return x[1:]
    return None


def one(node, key, default=None):
    v = field(node, key)
    return v[0] if v else default


def numbers(v):
    if v is None:
        return []
    if len(v) == 1 and isinstance(v[0], list):
        v = v[0]
    return [int(x) for x in v if isinstance(x, (int, float))]


# Rock Band ranks to Clone Hero's 0-6 tiers.
TIERS = {
    "guitar": [1, 139, 176, 221, 267, 333, 409],
    "bass": [1, 135, 181, 228, 293, 364, 436],
    "drum": [1, 124, 151, 178, 242, 345, 448],
    "vocals": [1, 132, 175, 218, 279, 353, 427],
    "keys": [1, 153, 211, 269, 327, 385, 443],
    "band": [1, 163, 215, 243, 267, 292, 345],
}


def tier(part, rank):
    if not rank:
        return -1
    return max(i for i, t in enumerate(TIERS[part]) if rank >= t)


# ------------------------------------------------------------------ art
def decode_art(data):
    """png_xbox: a 32-byte header (bits per pixel at 1, width at 8, big endian), then DXT1 or DXT5 with its 16-bit words swapped."""
    bpp = data[1]
    w = h = int.from_bytes(data[8:10], "big")  # 256 or 512; Rock Band covers are square
    fourcc, block = (b"DXT1", 8) if bpp == 4 else (b"DXT5", 16)
    size = (w // 4) * (h // 4) * block
    raw = data[32:32 + size]
    sw = bytearray(len(raw))
    sw[0::2], sw[1::2] = raw[1::2], raw[0::2]
    dds = (b"DDS " + struct.pack("<7I", 124, 0x81007, h, w, size, 0, 0) + b"\0" * 44 +
           struct.pack("<2I", 32, 4) + fourcc + b"\0" * 20 + struct.pack("<I", 0x1000) + b"\0" * 16)
    with tempfile.NamedTemporaryFile(suffix=".dds", delete=False) as t:
        t.write(dds + bytes(sw))
    try:
        return Image.open(t.name).convert("RGB")
    finally:
        os.unlink(t.name)


# ------------------------------------------------------------------ convert
def safe(s):
    """A folder name every way of copying to the Switch accepts: ASCII only.
    Its USB (MTP) connection refuses names with accents or ñ, so they are
    spelled without them here; song.ini keeps the real title for the game."""
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode("ascii")
    return re.sub(r'[<>:"/\\|?*\x00-\x1f]', "", s).strip().rstrip(".")


def convert(package: Path, out_dir: Path):
    pkg = Stfs(package.read_bytes())
    files = pkg.files()
    dta_path = next((p for p in files if p.lower().endswith("songs.dta")), None)
    if not dta_path:
        print(f"{package.name}: no songs.dta, skipped")
        return
    raw = pkg.read(files[dta_path])
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError:
        text = raw.decode("latin-1")
    charter = (re.search(r";Song authored by (.+)", text) or [None, ""])[1].strip()
    for song in parse_dta(text):
        if not isinstance(song, list):
            continue
        name, artist = one(song, "name", "Unknown"), one(song, "artist", "Unknown")
        inner = field(song, "song") or []
        base = one(inner, "name", "")
        mid = next((p for p in files if p.lower() == (base + ".mid").lower()), None)
        mogg = next((p for p in files if p.lower() == (base + ".mogg").lower()), None)
        if not mid or not mogg:
            print(f"{package.name}: {name}: chart or audio missing, skipped")
            continue
        audio = pkg.read(files[mogg])
        version, offset = struct.unpack("<II", audio[:8])
        if version != 0x0A:
            print(f"{package.name}: {name}: encrypted audio, skipped")
            continue
        folder = out_dir / safe(f"{artist} - {name}" + (f" ({charter})" if charter else ""))
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "notes.mid").write_bytes(pkg.read(files[mid]))
        art = next((p for p in files if p.lower().startswith(base.rsplit("/", 1)[0].lower() + "/gen/")
                    and p.lower().endswith(".png_xbox")), None)
        if art:
            try:
                decode_art(pkg.read(files[art])).save(folder / "album.png")
            except Exception as e:  # art is a nicety; the song plays without it
                print(f"  album art not converted: {e}")
        # Which mogg channels belong to which instrument; the rest is backing.
        tracks = field(inner, "tracks") or []
        if len(tracks) == 1 and isinstance(tracks[0], list) and tracks[0] and isinstance(tracks[0][0], list):
            tracks = tracks[0]
        channels = {}
        for t in tracks:
            if isinstance(t, list) and t:
                channels[t[0]] = numbers(t[1:])
        with tempfile.NamedTemporaryFile(suffix=".ogg", delete=False) as t:
            t.write(audio[offset:])
        try:
            total = int(subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                                        "stream=channels", "-of", "csv=p=0", t.name],
                                       capture_output=True, text=True, check=True).stdout.strip())
            used = {c for cs in channels.values() for c in cs}
            stems = {"drums": channels.get("drum"), "bass": channels.get("bass"), "guitar": channels.get("guitar"),
                     "vocals": channels.get("vocals"), "keys": channels.get("keys"),
                     "song": [c for c in range(total) if c not in used]}
            jobs = []
            for stem, cs in stems.items():
                cs = [c for c in (cs or []) if c < total]
                if not cs:
                    continue
                left, right = cs[0], cs[1] if len(cs) > 1 else cs[0]
                # Backing with more than two channels (crowd, extras) is summed down.
                if stem == "song" and len(cs) > 2:
                    lefts, rights = "+".join(f"c{c}" for c in cs[0::2]), "+".join(f"c{c}" for c in cs[1::2])
                    pan = f"pan=stereo|c0={lefts}|c1={rights}"
                else:
                    pan = f"pan=stereo|c0=c{left}|c1=c{right}"
                jobs.append(subprocess.Popen(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i", t.name,
                                              "-filter_complex", f"[0:a]{pan}[o]", "-map", "[o]", "-c:a", "libopus",
                                              "-b:a", "128k", str(folder / f"{stem}.opus")]))
            for j in jobs:
                if j.wait():
                    raise RuntimeError("ffmpeg failed")
        finally:
            os.unlink(t.name)
        rank = {r[0]: r[1] for r in (field(song, "rank") or []) if isinstance(r, list) and len(r) > 1}
        preview = field(song, "preview") or [0]
        ini = {
            "name": name, "artist": artist, "album": one(song, "album_name", ""),
            "album_track": one(song, "album_track_number", ""), "year": one(song, "year_released", ""),
            "genre": str(one(song, "genre", "")).replace("poprock", "Pop-Rock").title(),
            "charter": charter, "song_length": one(song, "song_length", ""),
            "preview_start_time": int(preview[0]) if preview else 0,
            "diff_band": tier("band", rank.get("band")), "diff_guitar": tier("guitar", rank.get("guitar")),
            "diff_bass": tier("bass", rank.get("bass")), "diff_drums": tier("drum", rank.get("drum")),
            "diff_vocals": tier("vocals", rank.get("vocals")), "diff_keys": tier("keys", rank.get("keys")),
            "icon": "rb3", "loading_phrase": "Converted from Rock Band for Switch Hero.",
        }
        with open(folder / "song.ini", "w", encoding="utf-8") as f:
            f.write("[song]\n")
            for k, v in ini.items():
                if v != "":
                    f.write(f"{k} = {v}\n")
        print(f"{package.name}: {artist} - {name} -> {folder.name}")


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    out = Path(sys.argv[1])
    for p in sys.argv[2:]:
        try:
            convert(Path(p), out)
        except Exception as e:
            print(f"{Path(p).name}: failed: {e}")


if __name__ == "__main__":
    main()
