#!/usr/bin/env python3
"""Lists every .laycuepack in this folder in index.json, which is what "Get more packs" in Laycue reads.

Add a pack: save it from Laycue (Theme packs > Save my look > Share), put the file here, run this, commit both.
"""
import base64
import copy
import hashlib
import io
import json
import pathlib
import re

from PIL import Image  # pip install pillow

HERE = pathlib.Path(__file__).resolve().parent
PICTURES = ("pictureData", "badgeData")


def thumbnail(data):
    picture = Image.open(io.BytesIO(base64.b64decode(data)))
    picture.thumbnail((480, 480))
    out = io.BytesIO()
    if picture.mode == "RGBA":
        picture.save(out, "PNG")
    else:
        picture.convert("RGB").save(out, "JPEG", quality=78)
    return base64.b64encode(out.getvalue()).decode()


entries = []
for path in sorted(HERE.glob("*.laycuepack")):
    if not re.fullmatch(r"[a-z0-9-]{1,64}\.laycuepack", path.name):
        raise SystemExit(f"{path.name}: use small letters, digits and dashes only")
    raw = path.read_bytes()
    preview = copy.deepcopy(json.loads(raw))
    # The list stays small: its pictures are thumbnails, the real ones come with the download.
    for part in ("lyrics", "scripture"):
        for key in PICTURES:
            if preview[part].get(key):
                preview[part][key] = thumbnail(preview[part][key])
    entries.append({"file": path.name, "sha256": hashlib.sha256(raw).hexdigest(), "preview": preview})

(HERE / "index.json").write_text(json.dumps({"version": 1, "packs": entries}, indent=1) + "\n")
print(f"{len(entries)} packs listed")
