#!/usr/bin/env python3
"""scripts/md5-models.py -- the table of the models that the re-release's stand for (FIX575), and of their skins (FIX577).

  python3 -I scripts/md5-models.py DATA DEMO PATCH > build/rm_md5files.h &&
    mv build/rm_md5files.h src/client/refresh/metal/header/rm_md5files.h

(by another file, so that a run that refuses a source leaves the table as it is)

DATA is the directory that holds baseq2/, xatrix/, rogue/, ctf/ and rerelease/, DEMO is
q2-314-demo-x86.exe and PATCH is q2-3.20-x86-full-ctf.exe. Each is read only, and a file that has not
the MD5 checksum below is refused: a folder with changed files would put them into the table.

The table has names, sizes and checksums, no game data. Three lists:

  rm_md5_stock      every MD2 file of the 1997 game, its demo, its patch and the three packs that has a
                    detailed model of its name in the re-release. One name can have several.
  rm_md5_rerelease  the re-release's detailed models: the size and the checksum of the .md5mesh file
                    and the .md5anim file behind it, under the name of the MD2.
  rm_md5_images     what those are painted with: every file that the same sources have for a skin that an
                    MD2 of the first list names, and the images beside the detailed models. The _glow
                    images are left out, as the game does not draw them.

What was read goes to standard error, a line for each source.

Exit status: 0 the table is written; 1 a source is not the one it has to be; 2 a usage error.
Python 3.9 (the macOS python3), standard library only."""

import hashlib
import io
import os
import struct
import sys
import zipfile

HEAD = """/*
 * Copyright (C) 2026 Portmanbeau Quake II contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * =======================================================================
 *
 * Made by scripts/md5-models.py: do not edit. The names, sizes and
 * checksums (rm_md5_sum) of the original game's MD2 files and of the
 * re-release's MD5 models that stand for them (FIX575), and of the images
 * of both (FIX577).
 * For rm_md5pure.c alone.
 *
 * =======================================================================
 */
"""

# the source, its MD5 checksum (doc/020_installation.md has all but the demo's pak0 and the re-release's)
SOURCES = (
    ("baseq2/pak0.pak", "1ec55a724dc3109fd50dde71ab581d70"),
    ("baseq2/pak1.pak", "42663ea709b7cd3eb9b634b36cfecb1a"),
    ("baseq2/pak2.pak", "c8217cc5557b672a87fc210c2347d98d"),
    ("xatrix/pak0.pak", "f5e7b04f7d6b9530c59c5e1daa873b51"),
    ("rogue/pak0.pak", "5e2ecbe9287152a1e6e0d77b3f47dcb2"),
    ("ctf/pak0.pak", "1f6bd3d4c08f7ed8c037b12fcffd2eb5"),
)
RERELEASE = ("rerelease/baseq2/pak0.pak", "95c6091b8ce35200b0c9ab99c57f76ae")
ARCHIVES = (
    ("the demo", "4d1cd4618e80a38db59304132ea0856c"),
    ("the patch", "490557d4a90ff346a175d865a2bade87"),
)


def die(text, status=1):
    print("md5-models: " + text, file=sys.stderr)
    sys.exit(status)


def checked(path, want):
    """The file at path, open for reading, when its MD5 checksum is want."""
    try:
        f = open(path, "rb")
    except OSError as e:
        die("%s: %s" % (path, e.strerror))
    have = hashlib.md5()
    for part in iter(lambda: f.read(1 << 20), b""):
        have.update(part)
    if have.hexdigest() != want:
        die("%s: its MD5 checksum is %s, not %s" % (path, have.hexdigest(), want))
    return f


def models(f, ends):
    """The files of the pak f whose names end so, by name in lower case."""
    f.seek(0)
    magic, at, size = struct.unpack("<4sii", f.read(12))
    if magic != b"PACK":
        die("a pak without its magic number")
    f.seek(at)
    entries = f.read(size)
    found = {}
    for i in range(0, size, 64):
        name = entries[i:i + 56].split(b"\0")[0].decode("ascii").lower()
        if name.endswith(ends):
            at, size_ = struct.unpack_from("<ii", entries, i + 56)
            f.seek(at)
            found[name] = f.read(size_)
    return found


def fnv(data):
    """rm_md5_sum: 64-bit FNV-1a."""
    h = 0xcbf29ce484222325
    for c in data:
        h = ((h ^ c) * 0x100000001b3) & 0xffffffffffffffff
    return h


def skins(md2):
    """The names of an MD2's skins, in lower case."""
    fields = struct.unpack_from("<17i", md2)
    count, first = fields[5], fields[11]
    return [md2[first + 64 * i:first + 64 * i + 64].split(b"\0")[0].decode("ascii").lower() for i in range(count)]


def rows(name, what, table):
    print("\n/* %s */\nconst rm_md5_file_t %s[] = {" % (what, name))
    for model, data in sorted(table):
        print('\t{ "%s", %d, 0x%016xull },' % (model, len(data), fnv(data)))
    print("\t{ NULL, 0, 0 }\n};")


def main():
    if len(sys.argv) != 4:
        die("usage: md5-models.py DATA DEMO PATCH", 2)
    root = sys.argv[1]
    new = models(checked(os.path.join(root, RERELEASE[0]), RERELEASE[1]), (".md5mesh", ".md5anim", ".png", ".tga"))
    detailed = {}
    for name in new:
        if name.endswith(".md5mesh"):
            detailed[name.replace("/md5/", "/")[:-8] + ".md2"] = new[name] + new[name[:-8] + ".md5anim"]
    print("%s: %d detailed models" % (RERELEASE[0], len(detailed)), file=sys.stderr)
    stock = set()
    pictures = set()

    def take(source, files):
        pictures.update((name, data) for name, data in files.items() if name.endswith(".pcx"))
        found = {name: data for name, data in files.items() if name.endswith(".md2")}
        have = {(name, data) for name, data in found.items() if name in detailed}
        print("%s: %d MD2 files, %d with a detailed model, %d of them new to the table" % (
            source, len(found), len(have), len(have - stock)), file=sys.stderr)
        stock.update(have)

    for source, want in SOURCES:
        take(source, models(checked(os.path.join(root, source), want), (".md2", ".pcx")))
    for (source, want), path in zip(ARCHIVES, sys.argv[2:]):
        loose = {}
        with zipfile.ZipFile(checked(path, want)) as z:
            for name in z.namelist():
                low = name.lower()
                if low.endswith(".pak"):
                    take(source + "'s " + low.split("data/")[-1], models(io.BytesIO(z.read(name)), (".md2", ".pcx")))
                elif low.endswith((".md2", ".pcx")):
                    loose[low.split("baseq2/")[-1]] = z.read(name)
        take(source + "'s loose files", loose)
    named = {skin for _, data in stock for skin in skins(data)}
    images = {(name, data) for name, data in pictures if name in named}
    print("%d files for the %d skins of those models" % (len(images), len(named)), file=sys.stderr)
    beside = {(name, data) for name, data in new.items()
              if "/md5/" in name and name.endswith((".png", ".tga")) and "_glow." not in name}
    print("%s: %d images beside the detailed models" % (RERELEASE[0], len(beside)), file=sys.stderr)
    print(HEAD, end="")
    rows("rm_md5_stock", "the original game's MD2 files that have a detailed model", stock)
    rows("rm_md5_rerelease", "the re-release's detailed models: the mesh file, and the animation file behind it", detailed.items())
    rows("rm_md5_images", "the skins of the first list's models, and the images beside the second's", images | beside)


main()
