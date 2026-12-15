"""비트맵 글꼴 굽기: 글자마다 그림 한 장 → 아틀라스 PNG 1장 + JSON

사용: python tools/make_font.py [글꼴 파일] [크기] [출력 이름]
기본: 굴림(gulim.ttc) 12px → Client/Bin/Resources/Sprites/common/font.png / font.json

- 원작 던파 이름표처럼 안티앨리어싱 없는 도트 글자 + 검은 1px 테두리 (흰 글자라 게임에서 색을 곱하면 글자만 색이 바뀌고 테두리는 검정 유지)
- 글자: ASCII(32~126) + 한글 호환 자모 + 완성형 한글 2350자(KS X 1001) + 몇 가지 기호
  → 이름에 무엇이 와도 거의 다 나온다. 없는 글자는 게임에서 '?'로 그림
- JSON은 dnf_atlas.py와 같은 형식(atlasW, atlasH, frames[x, y, w, h, ox, oy])이라 엔진 CSpriteSheet가 그대로 읽는다.
  추가 키: chars(프레임 i의 유니코드), advance(프레임 i 다음 글자까지 거리), line_height, ascent
  ox, oy = 줄 왼쪽 위(글자를 쓰기 시작하는 점) 기준 그림 위치
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "Client", "Bin", "Resources", "Sprites", "common")
ATLAS_W = 1024
OUTLINE = 1


def collect_chars():
    chars = [chr(c) for c in range(32, 127)]
    chars += [chr(c) for c in range(0x3131, 0x3164)]          # ㄱ ~ ㅣ
    chars += list("·…★☆♥♡○●◎◇◆□■△▲▽▼→←↑↓「」『』【】〈〉《》ⓒ×÷±°※")
    # 완성형 한글 2350자: CP949 두 바이트 0xB0A1 ~ 0xC8FE
    for hi in range(0xB0, 0xC9):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes([hi, lo]).decode("cp949")
            except UnicodeDecodeError:
                continue
            if "\uac00" <= ch <= "\ud7a3":
                chars.append(ch)
    seen, out = set(), []
    for ch in chars:
        if ch not in seen:
            seen.add(ch)
            out.append(ch)
    return out


def main():
    font_path = sys.argv[1] if len(sys.argv) > 1 else r"C:\Windows\Fonts\gulim.ttc"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 12
    name = sys.argv[3] if len(sys.argv) > 3 else "font"

    font = ImageFont.truetype(font_path, size)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent + OUTLINE * 2

    chars = collect_chars()
    glyphs = []  # (img, ox, oy, advance)
    for ch in chars:
        advance = int(round(font.getlength(ch)))
        box = font.getbbox(ch)  # 줄 왼쪽 위(글자 시작점) 기준
        if ch == " " or box[2] <= box[0] or box[3] <= box[1]:
            glyphs.append((None, 0, 0, advance))
            continue
        gw, gh = box[2] - box[0], box[3] - box[1]
        mask = Image.new("1", (gw + OUTLINE * 2, gh + OUTLINE * 2), 0)
        d = ImageDraw.Draw(mask)
        d.fontmode = "1"  # 안티앨리어싱 끔 (도트 글자)
        d.text((OUTLINE - box[0], OUTLINE - box[1]), ch, font=font, fill=1)

        # 테두리 = 글자를 사방 1px 넓힌 것. 아래에 검정, 위에 흰 글자
        w, h = mask.size
        src = mask.load()
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dst = img.load()
        for y in range(h):
            for x in range(w):
                if src[x, y]:
                    dst[x, y] = (255, 255, 255, 255)
                    continue
                near = any(
                    0 <= x + dx < w and 0 <= y + dy < h and src[x + dx, y + dy]
                    for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                )
                if near:
                    dst[x, y] = (0, 0, 0, 255)
        glyphs.append((img, box[0] - OUTLINE, box[1] - OUTLINE, advance))  # 그림 왼쪽 위 = 글자 시작점 + (bbox - 테두리)

    # 줄 단위로 채워 넣기 (글자 사이 1px 여백 → 점 샘플링이라도 옆 글자를 읽지 않게)
    x = y = 0
    row_h = 0
    places = []
    for img, ox, oy, adv in glyphs:
        if img is None:
            places.append((0, 0, 0, 0))
            continue
        w, h = img.size
        if x + w + 1 > ATLAS_W:
            x = 0
            y += row_h + 1
            row_h = 0
        places.append((x, y, w, h))
        x += w + 1
        row_h = max(row_h, h)
    atlas_h = y + row_h + 1
    atlas_h = 1 << (atlas_h - 1).bit_length()

    atlas = Image.new("RGBA", (ATLAS_W, atlas_h), (0, 0, 0, 0))
    frames = []
    for (img, ox, oy, adv), (px, py, w, h) in zip(glyphs, places):
        if img is not None:
            atlas.paste(img, (px, py))
        frames.append({"x": px, "y": py, "w": w, "h": h, "ox": ox, "oy": oy})

    os.makedirs(OUT_DIR, exist_ok=True)
    atlas.save(os.path.join(OUT_DIR, name + ".png"))
    data = {
        "atlasW": ATLAS_W,
        "atlasH": atlas_h,
        "line_height": line_h,
        "ascent": ascent,
        "outline": OUTLINE,
        "chars": [ord(c) for c in chars],
        "advance": [g[3] for g in glyphs],
        "frames": frames,
    }
    with open(os.path.join(OUT_DIR, name + ".json"), "w", encoding="utf-8") as f:
        json.dump(data, f, separators=(",", ":"))
    print(f"{name}: 글자 {len(chars)}개, 아틀라스 {ATLAS_W}x{atlas_h}, 줄 높이 {line_h}")


if __name__ == "__main__":
    main()
