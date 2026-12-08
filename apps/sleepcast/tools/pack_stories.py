#!/usr/bin/env python3
"""Pack stories for sleepcast: any audio in, a LittleFS image of the board's
`stories` partition out.

    apps/sleepcast/tools/pack_stories.py IN_DIR OUT_DIR

`tools/lab sleepcast stories IN_DIR` runs this, then writes the image to the
board. Each audio file in IN_DIR (anything ffmpeg reads: MP3, M4A/AAC, WAV,
FLAC, Ogg, AIFF, ...) becomes MP3, mono, 24 kHz, constant bitrate, loudness-
normalised (-16 LUFS integrated, -1.5 dB true peak: all stories equally loud,
for a small speaker), with no tags or Xing header: plain MP3 frames for the
device's decoder. 32 kbps if it all fits, else 24, then 16. stories.json lists
them (file, title from the file name, length). Writes OUT_DIR/stories/ (the
files) and OUT_DIR/stories.bin (the image), the image only as many blocks as
the stories need: the device takes LittleFS's size from its superblock, so
only that much of the partition is erased and written.
Needs ffmpeg and ffprobe (brew install ffmpeg) and littlefs-python (.venv).
"""
import csv
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PARTITIONS = os.path.join(HERE, "..", "partitions.csv")
RATE = 24000
BITRATES = (32, 24, 16)          # kbps, tried in turn until it all fits
LOUDNORM = "loudnorm=I=-16:TP=-1.5:LRA=11"
BLOCK = 4096                     # the flash sector; esp_littlefs's block size
NAME_MAX = 64                    # CONFIG_LITTLEFS_OBJ_NAME_LEN
HEADROOM = 0.03                  # of the partition, for LittleFS's own blocks


def partition(name):
    """(offset, size) of a partition in partitions.csv."""
    with open(PARTITIONS) as f:
        rows = [r for r in csv.reader(line for line in f if line.strip() and not line.lstrip().startswith("#"))]
    for r in rows:
        r = [c.strip() for c in r]
        if r and r[0] == name:
            return int(r[3], 0), int(r[4], 0)
    sys.exit(f"no {name} partition in {PARTITIONS}")


def has_audio(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream=index",
                        "-of", "csv=p=0", path], capture_output=True, text=True)
    return r.returncode == 0 and r.stdout.strip() != ""


def duration_ms(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path],
                       capture_output=True, text=True, check=True)
    return int(round(float(r.stdout.strip()) * 1000))


def encode(src, dst, kbps):
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", src, "-vn", "-map_metadata", "-1",
                    "-ac", "1", "-ar", str(RATE), "-af", LOUDNORM,
                    "-c:a", "libmp3lame", "-b:a", f"{kbps}k",
                    "-write_xing", "0", "-id3v2_version", "0", "-write_id3v1", "0", "-f", "mp3", dst],
                   check=True)


def title_of(path):
    stem = os.path.splitext(os.path.basename(path))[0]
    stem = re.sub(r"^\d+[\s._-]*", "", stem) or stem      # a leading "01 - " goes
    return re.sub(r"[_]+", " ", stem).strip()[:60]


def build_image(files_dir, image, max_blocks, LittleFS):
    """The files into a LittleFS image of as few blocks as they fit in (some
    slack for LittleFS's own), written to image. Returns its block count."""
    from littlefs import LittleFSError
    names = sorted(os.listdir(files_dir))
    data = sum(-(-os.path.getsize(os.path.join(files_dir, n)) // BLOCK) for n in names)
    blocks = min(max_blocks, data + data // 50 + 16)
    while True:
        try:
            fs = LittleFS(block_size=BLOCK, block_count=blocks, name_max=NAME_MAX)
            for name in names:
                with open(os.path.join(files_dir, name), "rb") as src, fs.open(name, "wb") as dst:
                    dst.write(src.read())
            break
        except LittleFSError as e:
            if e.code != LittleFSError.Error.LFS_ERR_NOSPC or blocks == max_blocks:
                raise
            blocks = min(max_blocks, blocks + blocks // 10 + 16)
    with open(image, "wb") as f:
        f.write(fs.context.buffer)
    return blocks


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.strip())
    src_dir, out_dir = sys.argv[1], sys.argv[2]
    for tool in ("ffmpeg", "ffprobe"):
        if not shutil.which(tool):
            sys.exit(f"needs {tool} (brew install ffmpeg)")
    try:
        from littlefs import LittleFS
    except ImportError:
        sys.exit("needs littlefs-python (tools/lab setup)")

    offset, size = partition("stories")
    sources = sorted(os.path.join(src_dir, n) for n in os.listdir(src_dir)
                     if not n.startswith(".") and os.path.isfile(os.path.join(src_dir, n)))
    sources = [p for p in sources if has_audio(p)]
    if not sources:
        sys.exit(f"no audio files in {src_dir}")
    capacity = int(size * (1 - HEADROOM)) - 2 * BLOCK

    files_dir = os.path.join(out_dir, "stories")
    for kbps in BITRATES:
        shutil.rmtree(files_dir, ignore_errors=True)
        os.makedirs(files_dir)
        stories = []
        for i, src in enumerate(sources, 1):
            name = f"s{i:02d}.mp3"
            dst = os.path.join(files_dir, name)
            print(f"  {kbps} kbps  {os.path.basename(src)}", flush=True)
            encode(src, dst, kbps)
            stories.append({"file": name, "title": title_of(src), "ms": duration_ms(dst),
                            "bytes": os.path.getsize(dst)})
        total = sum(s["bytes"] for s in stories)
        if total <= capacity:
            break
        print(f"{total / 1e6:.1f} MB at {kbps} kbps doesn't fit {capacity / 1e6:.1f} MB", flush=True)
    else:
        for s in stories:
            print(f"  {s['bytes'] / 1e6:6.1f} MB  {s['ms'] / 60000:5.1f} min  {s['title']}")
        sys.exit(f"{total / 1e6:.1f} MB doesn't fit the {capacity / 1e6:.1f} MB story area even at 16 kbps: "
                 "leave some stories out")

    manifest = {"version": 1, "rate": RATE, "kbps": kbps, "stories": stories}
    with open(os.path.join(files_dir, "stories.json"), "w") as f:
        json.dump(manifest, f, indent=1)

    image = os.path.join(out_dir, "stories.bin")
    blocks = build_image(files_dir, image, size // BLOCK, LittleFS)

    print(f"\n{len(stories)} stories, {kbps} kbps, {total / 1e6:.1f} of {capacity / 1e6:.1f} MB:")
    for s in stories:
        print(f"  {s['file']}  {s['ms'] / 60000:5.1f} min  {s['bytes'] / 1e6:5.2f} MB  {s['title']}")
    print(f"image: {image} ({blocks} of the partition's {size // BLOCK} blocks of {BLOCK}) for 0x{offset:x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
