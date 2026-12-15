"""
dnf_extract.py - 던파 NPK에서 프레임 PNG와 오프셋(meta.json)을 뽑는 스크립트

사용법 (PowerShell / cmd):
    pip install pillow
    python dnf_extract.py <NPK 파일 경로> <출력 폴더> [IMG 이름 필터]

예시:
    python dnf_extract.py raw_npk/sprite_monster_goblin.NPK extracted
    python dnf_extract.py raw_npk/sprite_character_swordman_equipment_avatar_skin.NPK extracted sm_body0000

결과:
    extracted/<NPK 이름>/<IMG 이름>/0000.png, 0001.png ...
    extracted/<NPK 이름>/<IMG 이름>/meta.json   (프레임별 크기와 오프셋)
    extracted/<NPK 이름>/_list.txt              (NPK 안의 IMG 목록과 결과)

지원: IMG 버전 2 (ARGB1555 / ARGB4444 / ARGB8888, 압축·비압축, 링크 프레임)
      IMG 버전 4·6 (팔레트. v6은 첫 번째 팔레트만 사용)
      IMG 버전 5 (DDS가 zlib 또는 Oodle로 압축된 것)
      Oodle 해제·BC7(BC7Prep 포함) 디코드는 tools/dnf_codec.dll (tools/build_codec.bat로 빌드).
        ooz(GPL-3) + DNFVision texture codec(MIT: bcdec, Apache-2.0: BC7Prep 역변환). 게임 코드에는 링크하지 않는 오프라인 도구.
      DLL이 없으면 해당 프레임은 _list.txt에 'skip'으로 표시됨.
"""
import io
import json
import os
import struct
import sys
import zlib
import ctypes

from PIL import Image

_CODEC = None


def codec():
    """tools/dnf_codec.dll (없으면 None)"""
    global _CODEC
    if _CODEC is None:
        dll = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools", "dnf_codec.dll")
        if not os.path.exists(dll):
            return None
        _CODEC = ctypes.CDLL(dll)
        _CODEC.ooz_decompress.restype = ctypes.c_int
        _CODEC.ooz_decompress.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t]
        _CODEC.bc7_decode.restype = ctypes.c_int
        _CODEC.bc7_decode.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_void_p),
                                      ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)]
        _CODEC.tex_free.argtypes = [ctypes.c_void_p]
    return _CODEC


def oodle_decompress(src, raw_size):
    """Oodle(Kraken/Leviathan 등) 해제. 실패하면 None."""
    c = codec()
    if c is None:
        return None
    dst = ctypes.create_string_buffer(raw_size + 64)  # ooz는 출력 뒤에 여유 공간이 필요함
    n = c.ooz_decompress(src, len(src), dst, raw_size)
    return dst.raw[:raw_size] if n == raw_size else None


def decode_dds(dds):
    """DDS → RGBA 이미지. BC7(DX10 헤더, BC7Prep 포함)은 DLL로, 나머지(DXT 등)는 PIL로."""
    if dds[84:88] == b"DX10":
        c = codec()
        if c is None:
            raise ValueError("BC7 DDS - tools/dnf_codec.dll 필요")
        out, w, h = ctypes.c_void_p(), ctypes.c_int(), ctypes.c_int()
        err = c.bc7_decode(dds, len(dds), ctypes.byref(out), ctypes.byref(w), ctypes.byref(h))
        if err != 0:
            raise ValueError("BC7 디코드 실패 (%d)" % err)
        try:
            return Image.frombytes("RGBA", (w.value, h.value), ctypes.string_at(out, w.value * h.value * 4))
        finally:
            c.tex_free(out)
    return Image.open(io.BytesIO(dds)).convert("RGBA")

NPK_MAGIC = b"NeoplePack_Bill\x00"
IMG_MAGIC = b"Neople Img File\x00"
NAME_KEY = (b"puchikon@neople dungeon and fighter " + b"DNF" * 100)[:256]

FMT_1555, FMT_4444, FMT_8888, FMT_LINK = 0x0E, 0x0F, 0x10, 0x11
COMP_NONE, COMP_ZLIB = 0x05, 0x06


def read_npk(path):
    """NPK 안의 (IMG 이름, 바이트) 목록을 돌려줌."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:16] != NPK_MAGIC:
        raise ValueError("NPK 파일이 아님: " + path)
    count = struct.unpack_from("<i", data, 16)[0]
    entries, pos = [], 20
    for _ in range(count):
        offset, size = struct.unpack_from("<ii", data, pos)
        raw = bytes(a ^ b for a, b in zip(data[pos + 8:pos + 264], NAME_KEY))
        name = raw.split(b"\x00")[0].decode("cp949", errors="replace")
        entries.append((name, data[offset:offset + size]))
        pos += 264
    return entries


def decode_pixels(fmt, raw, w, h):
    """원시 픽셀을 RGBA Image로 변환."""
    if fmt == FMT_8888:  # 저장 순서 B G R A
        return Image.frombuffer("RGBA", (w, h), raw[:w * h * 4], "raw", "BGRA", 0, 1)
    out = bytearray(w * h * 4)
    for i in range(w * h):
        v = raw[i * 2] | (raw[i * 2 + 1] << 8)
        if fmt == FMT_1555:
            a = 255 if v & 0x8000 else 0
            r, g, b = ((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31
        else:  # 4444
            a, r, g, b = ((v >> 12) & 15) * 17, ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17
        out[i * 4:i * 4 + 4] = bytes((r, g, b, a))
    return Image.frombuffer("RGBA", (w, h), bytes(out), "raw", "RGBA", 0, 1)


def read_palette(img_bytes, pos):
    """색상 수(int) + RGBA 4바이트 * 개수. (팔레트 바이트, 다음 위치)를 돌려줌."""
    n = struct.unpack_from("<i", img_bytes, pos)[0]
    return img_bytes[pos + 4:pos + 4 + n * 4], pos + 4 + n * 4


def decode_indexed(raw, w, h, palette):
    """v4~v6의 팔레트 프레임: 픽셀 1개 = 팔레트 인덱스 1바이트."""
    img = Image.frombytes("P", (w, h), raw[:w * h])
    img.putpalette(palette, rawmode="RGBA")
    return img.convert("RGBA")


def extract_img(img_bytes, out_dir):
    """IMG 하나를 PNG들과 meta.json으로 저장. 결과 문자열을 돌려줌."""
    if img_bytes[:16] != IMG_MAGIC:
        return "skip (IMG 헤더 아님 - 구버전 형식일 수 있음)"
    table_size, _, version, count = struct.unpack_from("<iiii", img_bytes, 16)
    if version not in (2, 4, 5, 6):
        return "skip (IMG 버전 %d - ExtractorSharp로 추출하세요)" % version

    # 0) 버전별 추가 헤더
    #   v4: 팔레트 1개 / v5: DDS 개수, 파일 크기, 팔레트 1개, DDS 테이블 / v6: 팔레트 여러 개(0번만 사용)
    pos, palette, dds_list = 32, b"", []
    if version == 5:
        dds_count = struct.unpack_from("<i", img_bytes, pos)[0]
        palette, pos = read_palette(img_bytes, pos + 8)
        for _ in range(dds_count):
            _, dfmt, _, length, full, dw, dh = struct.unpack_from("<7i", img_bytes, pos)
            dds_list.append({"length": length, "full": full})
            pos += 28
    elif version == 4:
        palette, pos = read_palette(img_bytes, pos)
    elif version == 6:
        pal_count = struct.unpack_from("<i", img_bytes, pos)[0]
        pos += 4
        for p in range(pal_count):
            pal, pos = read_palette(img_bytes, pos)
            if p == 0:
                palette = pal

    # 1) 인덱스 테이블 읽기
    table_start = pos
    frames = []
    for _ in range(count):
        fmt = struct.unpack_from("<i", img_bytes, pos)[0]
        if fmt == FMT_LINK:
            frames.append({"link": struct.unpack_from("<i", img_bytes, pos + 4)[0]})
            pos += 8
            continue
        comp, w, h, size, kx, ky, cw, ch = struct.unpack_from("<8i", img_bytes, pos + 4)
        fr = {"fmt": fmt, "comp": comp, "w": w, "h": h, "size": size,
              "x": kx, "y": ky, "canvasW": cw, "canvasH": ch}
        pos += 36
        if version == 5 and fmt > FMT_LINK:  # DDS 프레임: 어느 DDS의 어느 사각형인지가 더 붙어 있음
            _, dds_idx, left, top, right, bottom, _ = struct.unpack_from("<7i", img_bytes, pos)
            fr.update(dds=dds_idx, rect=(left, top, right, bottom))
            pos += 28
        frames.append(fr)
    if version == 2:
        pos = table_start + table_size  # v2는 테이블 크기가 헤더에 정확히 적혀 있음

    # 2) v5는 DDS 원본이 먼저, 그 다음 일반 프레임 픽셀이 순서대로 붙어 있음
    dds_images = []
    for d in dds_list:
        packed = img_bytes[pos:pos + d["length"]]
        try:
            dds_raw = zlib.decompress(packed)
        except zlib.error:  # 최신 v5는 DDS를 Oodle로 압축함(앞 2바이트 8C 0C)
            dds_raw = oodle_decompress(packed, d["full"])
            if dds_raw is None:
                return "skip (v5 DDS Oodle 해제 실패 - tools/ooz.dll 확인)"
        dds_images.append(decode_dds(dds_raw))
        pos += d["length"]

    os.makedirs(out_dir, exist_ok=True)
    meta = []
    for i, fr in enumerate(frames):
        if "link" in fr:
            meta.append({"index": i, "link": fr["link"]})
            continue
        if "dds" in fr:
            img = dds_images[fr["dds"]].crop(fr["rect"])
        else:
            raw = img_bytes[pos:pos + fr["size"]]
            pos += fr["size"]
            img = None
            if fr["w"] > 0 and fr["h"] > 0 and fr["size"] > 0:
                if fr["comp"] == COMP_ZLIB:
                    try:
                        raw = zlib.decompress(raw)
                    except zlib.error:  # 최신 파일은 일반 프레임도 Oodle로 압축함(앞 2바이트 8C 0C)
                        full = fr["w"] * fr["h"] * (4 if fr["fmt"] == FMT_8888 else 2)
                        raw = oodle_decompress(raw, full)
                        if raw is None:
                            return "skip (프레임 Oodle 해제 실패 - tools/dnf_codec.dll 확인)"
                # v4 이상에서 1555 + 압축 프레임은 실제로는 팔레트 인덱스 데이터
                if version != 2 and fr["fmt"] == FMT_1555 and fr["comp"] == COMP_ZLIB:
                    img = decode_indexed(raw, fr["w"], fr["h"], palette)
                else:
                    img = decode_pixels(fr["fmt"], raw, fr["w"], fr["h"])
        if img is not None:
            img.save(os.path.join(out_dir, "%04d.png" % i))
        meta.append({"index": i, "w": fr["w"], "h": fr["h"], "x": fr["x"], "y": fr["y"],
                     "canvasW": fr["canvasW"], "canvasH": fr["canvasH"]})

    # 링크 프레임은 원본 프레임 정보를 그대로 따라감
    for m in meta:
        if "link" in m:
            src = meta[m["link"]]
            m.update({k: src[k] for k in ("w", "h", "x", "y", "canvasW", "canvasH")}, file="%04d.png" % m["link"])
        else:
            m["file"] = "%04d.png" % m["index"]

    with open(os.path.join(out_dir, "meta.json"), "w", encoding="utf-8") as f:
        json.dump({"frameCount": len(meta), "frames": meta}, f, ensure_ascii=False, indent=1)
    return "ok (%d frames)" % len(meta)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return
    npk_path, out_root = sys.argv[1], sys.argv[2]
    name_filter = sys.argv[3] if len(sys.argv) > 3 else ""
    npk_name = os.path.splitext(os.path.basename(npk_path))[0]
    root = os.path.join(out_root, npk_name)
    os.makedirs(root, exist_ok=True)

    lines = []
    for img_name, img_bytes in read_npk(npk_path):
        if name_filter and name_filter not in img_name:
            continue
        sub = img_name.replace("\\", "/").split("/")[-1].replace(".img", "")
        try:
            result = extract_img(img_bytes, os.path.join(root, sub))
        except Exception as e:  # 형식이 다른 IMG가 섞여 있어도 나머지는 계속 진행
            result = "error (%s)" % e
        lines.append("%s\t%s" % (img_name, result))
        print(img_name, "->", result)

    with open(os.path.join(root, "_list.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    main()
