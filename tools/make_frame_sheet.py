"""몸 + 무기(c, b)를 게임과 같은 순서로 합성한 프레임 참고 시트 (번호 + 지금 쓰는 클립 이름 표시).
사용법: python tools/make_frame_sheet.py <출력 PNG> [직업, 기본 asura]
원본 아틀라스(body.png 등)는 건드리지 않는다."""
import json, os, sys
from PIL import Image, ImageDraw, ImageFont

E = 'Resources/_extracted/'
JOB = sys.argv[2] if len(sys.argv) > 2 else 'asura'
# 캐릭터별 레이어 (뒤 -> 앞). 플레이어 = 구운 몸 + 무기 c + b, 몬스터 = 몸 하나
SHEETS = {
    'bandit': [E + 'sprite_monster_cataclysm_newtutorial_atfighter_forest_bandit/bandit_member'],
    'goblin': [E + '_baked/goblin_body'],   # body0 + weapon1 (Client/Bin/Resources/Sprites/goblin/avatar.json)
    'taucaptain': [E + '_baked/taucaptain_body'],   # body + weapon (Client/Bin/Resources/Sprites/taucaptain/avatar.json)
}
LAYERS = SHEETS.get(JOB, [E + '_baked/' + JOB + '_body',                                     # 몸
          E + 'sprite_character_swordman_equipment_weapon_katana/katana0000c',     # 무기 c (칼날)
          E + 'sprite_character_swordman_equipment_weapon_katana/katana0000b'])    # 무기 b (손잡이)
ANIM = 'Client/Bin/Resources/Sprites/' + JOB + '/anim.json'

metas = [json.load(open(l + '/meta.json'))['frames'] for l in LAYERS]
CW0, CH0 = metas[0][0].get('canvasW', 500), metas[0][0].get('canvasH', 500)
N = len(metas[0])

def frame(meta, i):
    m = meta[i]
    while 'link' in m:
        m = meta[m['link']]
    return m

def compose(i):
    can = Image.new('RGBA', (CW0, CH0), (0, 0, 0, 0))
    for l, meta in zip(LAYERS, metas):
        if i >= len(meta):
            continue
        m = frame(meta, i)
        if 'file' in m and m['w'] > 1:
            can.alpha_composite(Image.open(l + '/' + m['file']).convert('RGBA'), (m['x'], m['y']))
    return can

frames = [compose(i) for i in range(N)]

# 모든 프레임을 담는 공통 영역 (기준점 위치가 칸마다 같도록)
x0, y0, x1, y1 = CW0, CH0, 0, 0
for f in frames:
    bb = f.getbbox()
    if bb:
        x0, y0, x1, y1 = min(x0, bb[0]), min(y0, bb[1]), max(x1, bb[2]), max(y1, bb[3])
PAD = 4
box = (x0 - PAD, y0 - PAD, x1 + PAD, y1 + PAD)
CW, CH = box[2] - box[0], box[3] - box[1]

# 프레임 → 클립 이름 (anim.json)
anim = json.load(open(ANIM, encoding='utf-8'))
pivot = anim['pivot']
labels = {}
for name, c in anim['anims'].items():
    for i in range(c['start'], c['end'] + 1):
        labels.setdefault(i, []).append(name)

try:
    font = ImageFont.truetype('C:/Windows/Fonts/consola.ttf', 16)
    small = ImageFont.truetype('C:/Windows/Fonts/consola.ttf', 12)
except OSError:
    font = small = ImageFont.load_default()

COLS, HEAD = (8 if N <= 40 else 10), 22
rows = (N + COLS - 1) // COLS
sheet = Image.new('RGB', (COLS * CW, rows * (CH + HEAD)), (44, 46, 54))
d = ImageDraw.Draw(sheet)
for i, f in enumerate(frames):
    cx, cy = (i % COLS) * CW, (i // COLS) * (CH + HEAD)
    bg = (52, 56, 66) if (i // COLS + i % COLS) % 2 == 0 else (46, 49, 58)    # 칸 구분용 체크무늬
    d.rectangle([cx, cy, cx + CW - 1, cy + CH + HEAD - 1], fill=bg)
    sheet.paste(f.crop(box), (cx, cy + HEAD), f.crop(box))
    px, py = cx + pivot['x'] - box[0], cy + HEAD + pivot['y'] - box[1]       # 발밑 기준점
    d.line([px - 6, py, px + 6, py], fill=(255, 80, 80)); d.line([px, py - 6, px, py + 6], fill=(255, 80, 80))
    d.text((cx + 4, cy + 3), str(i), fill=(255, 230, 60), font=font)
    if i in labels:
        d.text((cx + 44, cy + 5), ','.join(labels[i]), fill=(120, 220, 255), font=small)
    d.rectangle([cx, cy, cx + CW - 1, cy + CH + HEAD - 1], outline=(25, 26, 30))

out = sys.argv[1]
os.makedirs(os.path.dirname(out), exist_ok=True)
sheet.save(out)
print(out, sheet.size, 'cell', CW, CH, 'frames', N)
