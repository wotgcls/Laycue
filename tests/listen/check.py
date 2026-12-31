#!/usr/bin/env python3
"""Starts the real laycue-listen program from an installed or built plugin and checks that it hears a reference.

Usage: check.py <folder that holds the plugin> . CI runs it on Windows, macOS and Linux, on what the installers carry.
The speech is made by the flite synthesiser, not a person.
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import wave

here = pathlib.Path(__file__).resolve().parent
name = "laycue-listen.exe" if os.name == "nt" else "laycue-listen"
programs = [p for p in pathlib.Path(sys.argv[1]).rglob(name)
            if p.is_file() and (p.parent / "model").is_dir() and (p.parent / "words").is_dir()]
if not programs:
    sys.exit(f"No {name} with its voice files under {sys.argv[1]}")

phrases = '["john", "chapter", "verse", "verses", "one", "two", "three", "six", "sixteen", "sixty", "[unk]"]\n'
with wave.open(str(here / "john-3-16.wav")) as wav:
    sound = wav.readframes(wav.getnframes())

for program in programs:
    # Its two ways of listening: for the names of references, and dictation.
    for mode, before in (("names", phrases.encode()), ("words", b"")):
        # From another folder: it has to find its files by itself, as it must when OBS starts it.
        done = subprocess.run([str(program.resolve()), mode], input=before + sound, capture_output=True, timeout=120,
                              cwd=tempfile.gettempdir())
        heard = done.stdout.decode(errors="replace").splitlines()
        print(program, mode, "exit", done.returncode, heard[-3:], done.stderr.decode(errors="replace")[-500:])
        words = [h.lower().replace(",", "") for h in heard]
        said = ("chapter three verse sixteen", "chapter 3 verse 16")
        if done.returncode != 0 or "R" not in heard or not any(s in w for w in words for s in said):
            sys.exit(f"{mode}: it did not hear John chapter three verse sixteen")
