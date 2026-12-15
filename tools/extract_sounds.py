"""사운드 표(Data/sounds.json)에 적힌 파일만 원작에서 뽑아 Client/Bin/Resources/Sounds/로 복사한다.

  python tools/extract_sounds.py [원작 폴더]   (기본 C:/Program Files (x86)/DNF)

- "bgm/이름.ogg" = 원작 Music 폴더의 같은 이름 파일. 원작 파일은 암호화돼 있어 복사하지 않는다 → 직접 구한 파일을 같은 이름으로 넣는다
- "sfx/이름.ogg" = SoundPacks의 NPK 안 파일. NPK는 머리(이름 목록)만 읽어 찾고, 찾은 것만 읽는다 (3GB를 다 읽지 않음)
  NPK 형식은 dnf_extract.py와 같다 (이미지 NPK와 같은 묶음 형식, 안에 ogg가 그대로 들어 있음)
- 원작 폴더는 읽기만 한다. 없는 파일은 마지막에 목록으로 알려 준다
"""
import json
import os
import shutil
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)
from dnf_extract import NPK_MAGIC, NAME_KEY  # noqa: E402

DATA = os.path.join(ROOT, "Client", "Bin", "Resources", "Data", "sounds.json")
OUT = os.path.join(ROOT, "Client", "Bin", "Resources", "Sounds")


def npk_index(path):
    """NPK 안 (파일 이름, 위치, 크기) 목록. 데이터는 읽지 않는다"""
    with open(path, "rb") as f:
        head = f.read(20)
        if head[:16] != NPK_MAGIC:
            return []
        count = struct.unpack_from("<i", head, 16)[0]
        table = f.read(264 * count)
    out = []
    for i in range(count):
        offset, size = struct.unpack_from("<ii", table, i * 264)
        raw = bytes(a ^ b for a, b in zip(table[i * 264 + 8:i * 264 + 264], NAME_KEY))
        name = raw.split(b"\x00")[0].decode("cp949", errors="replace").split("/")[-1]
        out.append((name, offset, size))
    return out


def main():
    game = sys.argv[1] if len(sys.argv) > 1 else "C:/Program Files (x86)/DNF"
    with open(DATA, encoding="utf-8") as f:
        table = json.load(f)

    wanted = sorted({p for item in table.values() for p in item.get("files", [])})
    missing = []

    # 배경음: 원작 Music 폴더 파일은 전용 암호화 형식("Neople Music File")이라 복사하지 않는다 (암호 해제는 하지 않음).
    # 평범한 ogg(OggS)일 때만 복사. 아니면 직접 구한 배경음을 Sounds/bgm/에 같은 이름으로 넣는다
    encrypted = []
    for rel in [p for p in wanted if p.startswith("bgm/")]:
        src = os.path.join(game, "Music", os.path.basename(rel))
        dst = os.path.join(OUT, rel)
        if os.path.exists(dst):
            continue                    # 이미 넣어 둔 파일은 그대로
        if not os.path.exists(src):
            missing.append(rel)
            continue
        with open(src, "rb") as f:
            if f.read(4) != b"OggS":
                encrypted.append(rel)
                continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(src, dst)

    # 효과음: 이름 → 상대 경로
    need = {os.path.basename(p): p for p in wanted if p.startswith("sfx/")}
    packs = os.path.join(game, "SoundPacks")
    for npk in sorted(os.listdir(packs)):
        if not need:
            break
        path = os.path.join(packs, npk)
        hits = [e for e in npk_index(path) if e[0] in need]
        if not hits:
            continue
        with open(path, "rb") as f:
            for name, offset, size in hits:
                if name not in need:
                    continue
                f.seek(offset)
                dst = os.path.join(OUT, need.pop(name))
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with open(dst, "wb") as o:
                    o.write(f.read(size))
                print(f"{npk}: {name}")
    missing += sorted(need.values())

    print(f"\n{len(wanted) - len(missing) - len(encrypted)} / {len(wanted)}개 복사 → {OUT}")
    if encrypted:
        print("암호화된 원작 배경음이라 건너뜀 (Sounds/ 아래에 직접 넣을 것):", " ".join(encrypted))
    if missing:
        print("못 찾음:", " ".join(missing))
        sys.exit(1)


if __name__ == "__main__":
    main()
