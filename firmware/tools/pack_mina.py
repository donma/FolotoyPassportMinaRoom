"""Prepare offline, silent JPEG frames from the local MinaRoomMuseSpace checkout."""
import argparse
import io
import json
from pathlib import Path
import subprocess
import re

from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT = Path(__file__).resolve().parents[1]
W, H, FRAMES = 240, 320, 80
GREETINGS = ["主人，見到你好開心。", "今天也想陪著你。", "辛苦了，來我身邊休息。", "有你在，心裡暖暖的。", "主人，我一直都在喔。", "今天也要好好照顧自己。", "累了就靠過來吧。", "想偷偷給你一個擁抱。", "你的笑容是我的寶藏。", "歡迎回來，我想你了。", "和你在一起真幸福。", "今天有沒有想我呢？", "慢慢來，我陪著你。", "願你的每一天都溫暖。", "主人，給你一個微笑。", "別太累，我會心疼喔。", "今天也喜歡你多一點。", "不管何時，我都陪著你。", "謝謝你來看我。", "偷偷把好心情送給你。", "在你身邊，時間真美好。", "主人，你是最棒的。", "有什麼心事，可以告訴我。", "我會一直為你加油。", "今天也一起度過吧。", "願你今晚睡個好覺。", "看到你，我就安心了。", "讓我陪你放鬆一下。", "你的努力，我都看見了。", "主人，記得喝點水喔。"]


def jpeg(image, quality):
    out = io.BytesIO()
    image.convert("RGB").save(out, "JPEG", quality=quality, subsampling=2,
                              optimize=True, progressive=False)
    return out.getvalue()


def chrome(image, number, name, font_path):
    # Render at 2x so Chinese text and the rounded glass panels remain legible.
    scale = 2
    base = image.resize((W * scale, H * scale), Image.Resampling.LANCZOS).convert("RGBA")
    layer = Image.new("RGBA", base.size)
    draw = ImageDraw.Draw(layer)
    font = lambda size: ImageFont.truetype(str(font_path), size * scale)
    def box(coords, radius, fill, outline):
        draw.rounded_rectangle(tuple(v * scale for v in coords), radius * scale,
                               fill=fill, outline=outline, width=scale)
    box((12, 12, 122, 37), 12, (24, 18, 17, 218), (224, 166, 95, 240))
    draw.text((20 * scale, 16 * scale), f"MINA  {number:02d} / 20", font=font(13),
              fill=(255, 222, 169, 255), anchor="lt")
    box((10, 257, 230, 307), 12, (24, 18, 17, 218), (224, 166, 95, 220))
    size = 16
    while size > 10 and draw.textlength(name, font=font(size)) > 204 * scale:
        size -= 1
    draw.text((120 * scale, 265 * scale), name, font=font(size),
              fill=(255, 235, 205, 255), anchor="mt")
    draw.text((120 * scale, 289 * scale), "UP/DOWN 換房  OK 動畫", font=font(11),
              fill=(255, 213, 153, 255), anchor="mt")
    return Image.alpha_composite(base, layer).convert("RGB").resize((W, H), Image.Resampling.LANCZOS)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--ffmpeg", required=True)
    parser.add_argument("--font", type=Path, required=True)
    parser.add_argument("--quality", type=int, default=35)
    args = parser.parse_args()
    outfits = json.loads((args.source / "catalog/outfits.json").read_text(encoding="utf-8"))["outfits"][:50]
    def duration(outfit):
        video = args.source / "assets/animations" / f"outfit-{outfit['id']:03}.mp4"
        info = subprocess.run([args.ffmpeg, "-hide_banner", "-i", str(video)], capture_output=True, text=True).stderr
        match = re.search(r"Duration: (\d+):(\d+):(\d+(?:\.\d+)?)", info)
        if not match:
            raise ValueError(f"Cannot read duration of {video}")
        h, m, s = match.groups()
        return int(h) * 3600 + int(m) * 60 + float(s), outfit["id"]
    outfits = sorted(outfits, key=duration)[:14]
    pack = bytearray()
    records = []
    counts = []
    for outfit_index, outfit in enumerate(outfits):
        number = outfit["id"]
        with Image.open(args.source / "assets/static" / f"outfit-{number:03}.webp") as src:
            still = ImageOps.fit(src.convert("RGB"), (W, H), Image.Resampling.LANCZOS)
        video = args.source / "assets/animations" / f"outfit-{number:03}.mp4"
        fps = 5
        command = [args.ffmpeg, "-v", "error", "-i", str(video), "-an", "-vf",
                   f"fps={fps},scale={W}:{H}:force_original_aspect_ratio=increase,crop={W}:{H}",
                   "-frames:v", str(FRAMES), "-f", "rawvideo", "-pix_fmt", "rgb24", "pipe:1"]
        raw = subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout
        frame_bytes = W * H * 3
        if not raw or len(raw) % frame_bytes:
            raise ValueError(f"Room {number} has incomplete video frames")
        images = [still]
        images += [Image.frombytes("RGB", (W, H), raw[i:i + frame_bytes])
                   for i in range(0, len(raw), frame_bytes)]
        row = []
        for image in images:
            data = jpeg(image, args.quality)
            row.append((len(pack), len(data)))
            pack.extend(data)
        # Frame 0 and frame 1 show the same still with different UI overlays.
        row.insert(1, row[0])
        counts.append(len(row) - 2)
        row.extend([row[-1]] * (FRAMES + 2 - len(row)))
        records.append(row)
        print(f"Room {number:02d}: {len(pack):,} bytes", flush=True)
    # Reserve space for the application and its dependencies in the factory partition.
    if len(pack) > 5_075_000:
        raise ValueError(f"Pack is {len(pack)} bytes; lower --quality to fit the 5.075 MB budget")
    (ROOT / "main/mina.pack").write_bytes(pack)
    lines = ["/* Generated by tools/pack_mina.py. */", "#pragma once", "#include <stdint.h>",
             "#define MINA_ROOMS 14", f"#define MINA_FRAMES {FRAMES}",
             "typedef struct { uint32_t offset; uint32_t length; } mina_record_t;",
             "static const uint8_t mina_frame_counts[MINA_ROOMS] = {" + ", ".join(map(str, counts)) + "};",
             "static const mina_record_t mina_records[MINA_ROOMS][MINA_FRAMES + 2] = {"]
    for row in records:
        lines.append("    {" + ", ".join(f"{{{off}u, {size}u}}" for off, size in row) + "},")
    lines.append("};\n")
    (ROOT / "main/mina_records.h").write_text("\n".join(lines), encoding="utf-8")
    font = ImageFont.truetype(str(args.font), 16)
    header = ["#pragma once", "#include <stdint.h>", f"#define MINA_GREETINGS {len(GREETINGS)}", "static const uint8_t mina_greetings[MINA_GREETINGS][600] = {"]
    for message in GREETINGS:
        img = Image.new("1", (200, 24))
        d = ImageDraw.Draw(img)
        size = 16
        message_font = font
        while size > 10 and d.textlength(message, font=message_font) > 196:
            size -= 1
            message_font = ImageFont.truetype(str(args.font), size)
        d.text((100, 12), message, font=message_font, fill=1, anchor="mm")
        header.append("{" + ",".join(str(b) for b in img.tobytes()) + "},")
    header.append("};\n")
    img = Image.new("1", (112, 24))
    ImageDraw.Draw(img).text((56, 12), "您好，主人", font=font, fill=1, anchor="mm")
    header.append("static const uint8_t mina_welcome[336] = {" + ",".join(str(b) for b in img.tobytes()) + "};\n")
    (ROOT / "main/mina_greetings.h").write_text("\n".join(header), encoding="utf-8")
    print(f"Packed {len(records)} rooms, {len(pack):,} bytes")


if __name__ == "__main__":
    main()
