"""던전 선택 창에 쓸 글자 이미지를 만든다.

엔진에 글꼴 렌더링이 없으므로 안내 문구는 미리 이미지로 굽는다 (맑은 고딕 굵게 + 어두운 외곽선).
던전 이름·썸네일은 원작 지도 아이콘(sprite_worldmap_act1)에 들어 있어서 만들지 않는다.

  python tools/make_dungeon_ui.py

결과 (dnf_atlas.py 형식): Client/Bin/Resources/Sprites/ui/ui_texts.png/.json  프레임 i = TEXTS[i]
"""
import json
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(ROOT, "Resources", "_extracted", "_ui", "ui_texts")
OUT = os.path.join(ROOT, "Client", "Bin", "Resources", "Sprites", "ui", "ui_texts.png")
FONT = r"C:\Windows\Fonts\malgunbd.ttf"

TEXTS = [   # 게임 코드가 번호로 찾는다 (DungeonSelect.cpp TEXT_*)
    "준비 중인 던전입니다",
]


def render_text(text, size, color=(255, 236, 190, 255)):
    font = ImageFont.truetype(FONT, size)
    l, t, r, b = font.getbbox(text)
    pad = 2
    img = Image.new("RGBA", (r - l + pad * 2, b - t + pad * 2), (0, 0, 0, 0))
    ImageDraw.Draw(img).text((pad - l, pad - t), text, font=font, fill=color, stroke_width=1, stroke_fill=(20, 12, 4, 255))
    return img


def main():
    os.makedirs(WORK, exist_ok=True)
    frames = []
    for i, text in enumerate(TEXTS):
        img = render_text(text, 14)
        name = f"{i:04d}.png"
        img.save(os.path.join(WORK, name))
        frames.append({"index": i, "w": img.width, "h": img.height, "x": 0, "y": 0, "file": name})
    with open(os.path.join(WORK, "meta.json"), "w", encoding="utf-8") as f:
        json.dump({"frameCount": len(frames), "frames": frames}, f, indent=1)
    subprocess.check_call([sys.executable, os.path.join(ROOT, "dnf_atlas.py"), WORK, OUT], stdout=subprocess.DEVNULL)
    print(f"texts {len(frames)} -> {OUT}")


if __name__ == "__main__":
    main()
