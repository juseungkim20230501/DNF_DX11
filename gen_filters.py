"""
Engine / Client .vcxproj.filters 생성기 (VS 솔루션 탐색기 폴더 정리).

사용: python gen_filters.py
 - 각 .vcxproj의 항목(ClCompile, ClInclude, FxCompile ...)을 읽어 아래 규칙표로 필터를 정한다.
 - 규칙표에 없는 파일은 "_Unsorted" 필터로 들어가고 콘솔에 출력된다 → 규칙표에 한 줄 추가 후 다시 실행.
 - 이미 있는 필터 GUID는 유지한다(다시 실행해도 diff가 생기지 않게).
 - VS에서 프로젝트를 연 채로 실행하면 "다시 로드" 창이 뜬다. 다시 로드하면 된다.
"""
import os
import re
import sys
import uuid
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.abspath(__file__))
NS = "http://schemas.microsoft.com/developer/msbuild/2003"

# 파일 이름(확장자 제외) → 필터. 위에서부터 먼저 맞는 규칙을 쓴다(정규식 전체 일치).
ENGINE_RULES = [
    (r"GameInstance", r"00. GameInstance"),
    (r"Timer", r"01. System\00. Timers"),
    (r"Timer_Manager", r"01. System\00. Timers\Manager"),
    (r"Graphic_Device", r"01. System\01. Device\Graphic"),
    (r"Input_Device", r"01. System\01. Device\Input"),
    (r"Level", r"02. Utility\00. Level"),
    (r"Level_Manager", r"02. Utility\00. Level\Manager"),
    (r"Prototype", r"02. Utility\01. Prototype"),
    (r"Prototype_Manager", r"02. Utility\01. Prototype\Manager"),
    (r"GameObject", r"02. Utility\02. GameObject"),
    (r"UIObject|ScreenFade", r"02. Utility\02. GameObject\UI"),
    (r"TimedBatch", r"02. Utility\02. GameObject"),
    (r"Camera|Camera2D", r"02. Utility\02. GameObject\Camera"),
    (r"Object_Manager", r"02. Utility\02. GameObject\Manager"),
    (r"Layer", r"02. Utility\02. GameObject\Manager\Layer"),
    (r"Renderer", r"02. Utility\03. Renderer"),
    (r"SpriteBatch", r"02. Utility\03. Renderer\SpriteBatch"),
    (r"Component", r"02. Utility\04. Component"),
    (r"Transform", r"02. Utility\04. Component\Transform"),
    (r"Texture", r"02. Utility\04. Component\Texture"),
    (r"Shader", r"02. Utility\04. Component\Shader"),
    (r"VIBuffer", r"02. Utility\04. Component\VIBuffer"),
    (r"VIBuffer_Rect", r"02. Utility\04. Component\VIBuffer\Rect"),
    (r"SpriteSheet", r"02. Utility\04. Component\Sprite\SpriteSheet"),
    (r"BitmapFont", r"02. Utility\04. Component\Sprite\BitmapFont"),
    (r"Animator", r"02. Utility\04. Component\Sprite\Animator"),
    (r"PipeLine", r"02. Utility\05. PipeLine"),
    (r"Box3|Ellipse3", r"02. Utility\06. Math"),
    (r"JsonUtil", r"02. Utility\07. Data"),
    (r"NetClient|SocketUtil", r"01. System\02. Network"),
    (r"MessageQueue|PacketAssembler", r"01. System\02. Network\Common"),
    (r"Sound_Manager", r"01. System\03. Sound"),
    (r"fmod.*", r"96. ThirdPartyLib\FMOD"),
    (r"Engine_.*", r"99. Defines"),
    (r"Shader_.*|Engine_Shader_Defines", r"03. ShaderFiles"),
]

CLIENT_RULES = [
    (r"MainApp", r"00. MainApp"),
    (r"NetSync", r"00. MainApp\Network"),
    (r"Packet", r"00. MainApp\Network\Packet"),
    (r"Level_Field|FieldData", r"01. Levels\Field"),
    (r"Level_Field_Debug", r"01. Levels\Field\Debug"),
    (r"FieldActors|FieldNetwork|CombatResolver", r"01. Levels\Field"),
    (r"Level_Loading", r"01. Levels\Loading"),
    (r"Loader", r"01. Levels\Loading\Loader"),
    (r"Actor", r"02. GameObjects\Actor"),
    (r"HitReaction", r"02. GameObjects\Actor\HitReaction"),
    (r"Player", r"02. GameObjects\Player"),
    (r"Player_Input", r"02. GameObjects\Player\Input"),
    (r"QuickSlot", r"02. GameObjects\Player\QuickSlot"),
    (r"ActionTable", r"02. GameObjects\Actor\Action"),
    (r"DeathBurst|DamageFont|HitEffect", r"02. GameObjects\Effect"),
    (r"Effect(Table|Player)", r"02. GameObjects\Actor\Effect"),
    (r"Asura", r"02. GameObjects\Player\Job\Asura"),
    (r"Monster", r"02. GameObjects\Monster"),
    (r"BackGround", r"02. GameObjects\Map"),
    (r"Camera_Player", r"02. GameObjects\Camera"),
    (r"DungeonSelect|DungeonResult|PartyUI|Hud|MonsterHud", r"03. UIObjects"),
    (r"im.*", r"96. ThirdPartyLib\ImGui"),
    (r"Shader_.*|Engine_Shader_Defines", r"97. ShaderFiles"),
    (r"Client|framework|Resource|targetver|small", r"98. Default"),
    (r"Client_Defines|Client_Enum", r"99. Defines"),
]

ITEM_TAGS = ["ClInclude", "ClCompile", "FxCompile", "None", "Image", "ResourceCompile", "Text"]


def pick_filter(path, rules):
    stem = os.path.splitext(os.path.basename(path))[0]
    # Client_Defines 처럼 더 구체적인 규칙이 아래에 있을 수 있으므로 "마지막으로 맞는 규칙"을 쓴다
    picked = None
    for pattern, filt in rules:
        if re.fullmatch(pattern, stem):
            picked = filt
    return picked


def read_old_guids(filters_path):
    guids = {}
    if os.path.exists(filters_path):
        text = open(filters_path, encoding="utf-8-sig").read()
        for name, guid in re.findall(r'<Filter Include="([^"]+)">\s*<UniqueIdentifier>(\{[^}]+\})', text):
            guids[name] = guid
    return guids


def xml_escape(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def generate(vcxproj_path, rules):
    tree = ET.parse(vcxproj_path)
    items = []  # (tag, include)
    for tag in ITEM_TAGS:
        for elem in tree.getroot().iter("{%s}%s" % (NS, tag)):
            inc = elem.get("Include")
            if inc:
                items.append((tag, inc))

    filters_path = vcxproj_path + ".filters"
    old_guids = read_old_guids(filters_path)

    assigned = []
    unsorted = []
    for tag, inc in items:
        filt = pick_filter(inc, rules)
        if filt is None:
            filt = "_Unsorted"
            unsorted.append(inc)
        assigned.append((tag, inc, filt))

    # 상위 필터까지 모두 등록
    all_filters = set()
    for _, _, filt in assigned:
        parts = filt.split("\\")
        for i in range(1, len(parts) + 1):
            all_filters.add("\\".join(parts[:i]))

    out = ['<?xml version="1.0" encoding="utf-8"?>',
           '<Project ToolsVersion="4.0" xmlns="%s">' % NS,
           "  <ItemGroup>"]
    for name in sorted(all_filters):
        guid = old_guids.get(name) or "{%s}" % uuid.uuid4()
        out += ['    <Filter Include="%s">' % xml_escape(name),
                "      <UniqueIdentifier>%s</UniqueIdentifier>" % guid,
                "    </Filter>"]
    out.append("  </ItemGroup>")

    for tag in ITEM_TAGS:
        group = [(inc, filt) for t, inc, filt in assigned if t == tag]
        if not group:
            continue
        out.append("  <ItemGroup>")
        for inc, filt in group:
            out += ['    <%s Include="%s">' % (tag, xml_escape(inc)),
                    "      <Filter>%s</Filter>" % xml_escape(filt),
                    "    </%s>" % tag]
        out.append("  </ItemGroup>")
    out.append("</Project>")

    # VS와 같은 형식: UTF-8 BOM + CRLF
    with open(filters_path, "w", encoding="utf-8-sig", newline="\r\n") as f:
        f.write("\n".join(out) + "\n")

    print("%s: %d items, %d filters" % (os.path.relpath(filters_path, ROOT), len(assigned), len(all_filters)))
    for inc in unsorted:
        print("  [_Unsorted] %s  -> gen_filters.py 규칙표에 추가하세요" % inc)
    return len(unsorted)


# 서버(콘솔) / 네트워크 테스트
SERVER_RULES = [
    (r"main", r"00. Main"),
    (r"Server", r"01. Server"),
    (r"Session", r"01. Server\Session"),
    (r"Server_Defines", r"99. Defines"),
    (r"Packet", r"98. Shared (Client)"),
]

TEST_RULES = [
    (r"NetTest", r"00. Tests"),
    (r"Server|Session", r"01. Server (shared source)"),
]

if __name__ == "__main__":
    n = 0
    n += generate(os.path.join(ROOT, "Engine", "Default", "Engine.vcxproj"), ENGINE_RULES)
    n += generate(os.path.join(ROOT, "Client", "Default", "Client.vcxproj"), CLIENT_RULES)
    n += generate(os.path.join(ROOT, "Server", "Default", "Server.vcxproj"), SERVER_RULES)
    n += generate(os.path.join(ROOT, "Tests", "Default", "NetTest.vcxproj"), TEST_RULES)
    sys.exit(1 if n else 0)
