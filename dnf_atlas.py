"""
dnf_atlas.py - dnf_extract.py 결과(IMG 폴더 하나)를 아틀라스 PNG 한 장 + 프레임 JSON으로 묶는 스크립트

사용법:
    python dnf_atlas.py <IMG 폴더> <출력 PNG 경로>

예시:
    python dnf_atlas.py Resources/_extracted/sprite_character_swordman_equipment_avatar_skin/sm_body0000 Resources/Sprites/swordman/body.png

결과:
    body.png   모든 프레임을 한 장에 모은 아틀라스 (링크 프레임은 한 번만 들어감)
    body.json  {"atlasW", "atlasH", "frames": [{"x", "y", "w", "h", "ox", "oy"}, ...]}
               x, y, w, h = 아틀라스 안 위치와 크기 / ox, oy = 원본 캔버스 기준 프레임 오프셋
               빈 프레임은 w = h = 0
"""
import json
import os
import sys

from PIL import Image

ATLAS_W = 2048
PADDING = 1  # 이웃 프레임 픽셀이 번지지 않도록 띄우는 간격


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return
    src_dir, out_png = sys.argv[1], sys.argv[2]
    meta = json.load(open(os.path.join(src_dir, "meta.json"), encoding="utf-8"))["frames"]

    # 1) 실제 이미지가 있는 파일만 모음 (링크 프레임은 원본 파일을 같이 씀)
    images = {}
    for m in meta:
        path = os.path.join(src_dir, m["file"])
        if m["w"] > 1 and m["h"] > 1 and m["file"] not in images and os.path.exists(path):
            images[m["file"]] = Image.open(path).convert("RGBA")

    # 2) 선반(shelf) 배치: 높은 것부터 한 줄씩 채우고, 넘치면 다음 줄
    rects, x, y, shelf_h = {}, 0, 0, 0
    for name in sorted(images, key=lambda n: -images[n].height):
        w, h = images[name].size
        if x + w > ATLAS_W:
            x, y, shelf_h = 0, y + shelf_h + PADDING, 0
        rects[name] = (x, y)
        x += w + PADDING
        shelf_h = max(shelf_h, h)
    atlas_h = y + shelf_h

    atlas = Image.new("RGBA", (ATLAS_W, atlas_h), (0, 0, 0, 0))
    for name, (rx, ry) in rects.items():
        atlas.paste(images[name], (rx, ry))

    # 3) 프레임 번호 순서대로 아틀라스 위치 + 오프셋 기록
    frames = []
    for m in meta:
        if m["file"] in rects:
            rx, ry = rects[m["file"]]
            w, h = images[m["file"]].size
            frames.append({"x": rx, "y": ry, "w": w, "h": h, "ox": m["x"], "oy": m["y"]})
        else:
            frames.append({"x": 0, "y": 0, "w": 0, "h": 0, "ox": m["x"], "oy": m["y"]})

    os.makedirs(os.path.dirname(out_png) or ".", exist_ok=True)
    atlas.save(out_png)
    with open(os.path.splitext(out_png)[0] + ".json", "w", encoding="utf-8") as f:
        json.dump({"atlasW": ATLAS_W, "atlasH": atlas_h, "frames": frames}, f, indent=1)
    print("%s: %d frames, %d images, atlas %dx%d" % (out_png, len(frames), len(images), ATLAS_W, atlas_h))


if __name__ == "__main__":
    main()
