"""
dnf_avatar.py - 몸(skin) + 아바타 부위(머리·모자·얼굴·상의·하의·신발·목·허리)를 프레임마다 한 장으로 합성(베이크)

왜: 부위마다 텍스처가 달라 그대로 그리면 캐릭터 하나에 드로우가 부위 수만큼 늘어난다.
    던파도 아바타를 합성해서 쓰므로, 몸 레이어 하나로 미리 구워 두고 무기(뒤 c / 앞 b)만 따로 그린다.

사용법:
    python dnf_avatar.py <설정 JSON>

설정 JSON 예 (Client/Bin/Resources/Sprites/ghostblade/avatar.json):
    {
      "extracted": "../../../../../Resources/_extracted",   (설정 파일 기준 상대 경로)
      "output": "../../../../../Resources/_extracted/_baked/ghostblade_body",  (결과: dnf_extract.py와 같은 IMG 폴더 형식)
      "layers": [                                           (뒤 -> 앞 순서)
        "sprite_character_swordman_equipment_avatar_neck/sm_neck0000x",
        "sprite_character_swordman_equipment_avatar_skin/sm_body0000",
        ...
      ]
    }

결과 폴더를 dnf_atlas.py에 넣으면 아틀라스 PNG + 프레임 JSON이 된다.
프레임 수는 가장 짧은 레이어(몸) 기준. 더 긴 부위는 앞부분만 쓰고 경고를 출력한다.
"""
import json
import os
import sys

from PIL import Image


def load_layer(path):
    meta = json.load(open(os.path.join(path, "meta.json"), encoding="utf-8"))["frames"]
    return path, meta


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    cfg_path = os.path.abspath(sys.argv[1])
    base = os.path.dirname(cfg_path)
    cfg = json.load(open(cfg_path, encoding="utf-8"))

    extracted = os.path.normpath(os.path.join(base, cfg["extracted"]))
    out_dir = os.path.normpath(os.path.join(base, cfg["output"]))
    layers = [load_layer(os.path.join(extracted, name)) for name in cfg["layers"]]

    # 프레임 수는 가장 짧은 레이어(보통 몸) 기준. 일부 부위는 몸 모션 뒤에 다른 모션 세트용 프레임이 더 붙어 있다
    frame_count = min(len(meta) for _, meta in layers)
    for name, (_, meta) in zip(cfg["layers"], layers):
        if len(meta) != frame_count:
            print("  [경고] %s: %d frames -> 앞 %d장만 사용" % (name, len(meta), frame_count))

    os.makedirs(out_dir, exist_ok=True)
    out_meta = []
    for i in range(frame_count):
        cw = max(meta[i].get("canvasW", 500) for _, meta in layers)
        ch = max(meta[i].get("canvasH", 500) for _, meta in layers)
        canvas = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))

        for path, meta in layers:
            m = meta[i]
            if m["w"] <= 1 or m["h"] <= 1:
                continue
            im = Image.open(os.path.join(path, m["file"])).convert("RGBA")
            canvas.alpha_composite(im, (m["x"], m["y"]))

        # 빈 곳을 잘라 내고, 잘라 낸 위치를 프레임 오프셋으로 기록 (원본 캔버스 좌표 유지 → 기준점 그대로)
        bbox = canvas.getbbox()
        name = "%04d.png" % i
        if bbox is None:
            out_meta.append({"index": i, "w": 0, "h": 0, "x": 0, "y": 0, "canvasW": cw, "canvasH": ch, "file": name})
            continue
        canvas.crop(bbox).save(os.path.join(out_dir, name))
        out_meta.append({"index": i, "w": bbox[2] - bbox[0], "h": bbox[3] - bbox[1], "x": bbox[0], "y": bbox[1],
                         "canvasW": cw, "canvasH": ch, "file": name})

    json.dump({"frameCount": frame_count, "frames": out_meta}, open(os.path.join(out_dir, "meta.json"), "w", encoding="utf-8"), indent=1)
    print("%s: %d frames, %d layers baked" % (out_dir, frame_count, len(layers)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
