#include "Loader.h"

#include "Asura.h"
#include "Monster.h"
#include "DeathBurst.h"
#include "DamageFont.h"
#include "HitEffect.h"
#include "BackGround.h"
#include "DungeonSelect.h"
#include "PartyUI.h"
#include "Hud.h"
#include "MonsterHud.h"
#include "DungeonResult.h"
#include "ScreenFade.h"
#include "EffectTable.h"
#include "Camera_Player.h"

#include <set>
#include "FieldData.h"

#include "GameInstance.h"

CLoader::CLoader(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
    : m_pDevice { pDevice }
    , m_pContext { pContext }
{
}

CLoader::~CLoader()
{
    Free();
}

uint32_t APIENTRY ThreadMain(void* pArg)
{
    /* WIC 텍스처 로더가 COM을 쓰므로 스레드마다 초기화 */
    if (FAILED(CoInitializeEx(nullptr, COINITBASE_MULTITHREADED)))
        return 1;

    auto pLoader = static_cast<CLoader*>(pArg);

    if (FAILED(pLoader->Start_Loading()))
    {
        CoUninitialize();
        return 1;
    }

    CoUninitialize();

    return 0;
}

HRESULT CLoader::Initialize(LEVEL eNextLevelID)
{
    m_eNextLevelID = eNextLevelID;

    InitializeCriticalSection(&m_CriticalSection);

    m_hThread = (HANDLE)_beginthreadex(nullptr, 0, ThreadMain, this, 0, nullptr);

    if (m_hThread == 0)
        return E_FAIL;

    return S_OK;
}

HRESULT CLoader::Start_Loading()
{
    HRESULT hr = {};

    /* 처음 한 번: 레벨이 바뀌어도 남는 리소스 (STATIC 레벨은 지워지지 않는다) */
    if (!s_isStaticReady)
    {
        if (FAILED(Ready_For_Static()))
            return E_FAIL;
        s_isStaticReady = true;
    }

    if (Is_FieldLevel(m_eNextLevelID))
        hr = Ready_For_Field(m_eNextLevelID);

    if (FAILED(hr))
        return E_FAIL;

    Set_LoadingText(TEXT("Loading Complete"));

    m_isFinished.store(true);

    return S_OK;
}

#ifdef _DEBUG
void CLoader::Print_Text()
{
    tchar_t szText[MAX_PATH] = {};

    EnterCriticalSection(&m_CriticalSection);
    lstrcpy(szText, m_szLoadingText);
    LeaveCriticalSection(&m_CriticalSection);

    SetWindowText(g_hWnd, szText);
}
#endif // _DEBUG

void CLoader::Set_LoadingText(const tchar_t* pText)
{
    EnterCriticalSection(&m_CriticalSection);
    lstrcpy(m_szLoadingText, pText);
    LeaveCriticalSection(&m_CriticalSection);
}

HRESULT CLoader::Add_SpriteSheet(uint32_t iLevel, const wstring_t& strPrototypeTag, const wstring_t& strPath)
{
    return CGameInstance::Get().Add_Prototype(iLevel, strPrototypeTag,
        CSpriteSheet::Create(m_pDevice, m_pContext, (strPath + TEXT(".png")).c_str(), (strPath + TEXT(".json")).c_str()));
}

HRESULT CLoader::Ready_Character(uint32_t iLevel, const string& strName, const wstring_t& strTagName, const vector<pair<wstring_t, wstring_t>>& Layers)
{
    const wstring_t strNameW = To_Wide(strName);
    const wstring_t strDir = TEXT("../Resources/Sprites/") + strNameW + TEXT("/");

    /* 레이어 시트: Prototype_Component_SpriteSheet_<태그><레이어> ← <폴더>/<파일> */
    for (auto& [strLayerTag, strFile] : Layers)
    {
        if (FAILED(Add_SpriteSheet(iLevel, TEXT("Prototype_Component_SpriteSheet_") + strTagName + strLayerTag, strDir + strFile)))
            return E_FAIL;
    }

    if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_Component_Animator_") + strTagName,
        CAnimator::Create(m_pDevice, m_pContext, (strDir + TEXT("anim.json")).c_str()))))
        return E_FAIL;

    /* 이펙트 시트 (Data/<이름>_effects.json에 나온 것. 없으면 건너뜀) */
    return CEffectTable::Ready_SheetPrototypes(m_pDevice, m_pContext, iLevel, strName,
        TEXT("../Resources/Data/") + strNameW + TEXT("_effects.json"), strDir);
}

HRESULT CLoader::Ready_For_Static()
{
    const uint32_t iStatic = ETOUI(LEVEL::STATIC);

    Set_LoadingText(TEXT("Loading Player..."));

    /* For. 아수라: Prototype_Component_SpriteSheet_Asura_Body / _Weapon_B / _Weapon_C, Animator_Asura, 이펙트 시트 */
    if (FAILED(Ready_Character(iStatic, "asura", TEXT("Asura"), {
        { TEXT("_Body"), TEXT("body") }, { TEXT("_Weapon_B"), TEXT("weapon_b") }, { TEXT("_Weapon_C"), TEXT("weapon_c") } })))
        return E_FAIL;

    /* For. Prototype_GameObject_Asura, BackGround (배경 오브젝트는 공통, 맵 시트는 레벨마다) */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_Asura"),
        CAsura::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_BackGround"),
        CBackGround::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    /* 필드 레벨 카메라 (레벨마다 Layer_Camera에 하나) */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_Camera_Player"),
        CCamera_Player::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    /* For. UI 시트 (Resources/Sprites/ui/<이름>): 던전 선택 창 공용 + dungeons.json의 지도·던전 아이콘 */
    /* + 파티·HUD (원작 인터페이스 그림: popup = 우클릭 메뉴 칸·창 테두리, popups02 = 메뉴 칸 2, commonbtn = 예/아니오 등, monster_hp, hud) */
    vector<string> UISheets = { "selectdungeon", "selectdungeon02", "ui_texts", "popup", "popups02", "commonbtn", "monster_hp", "hud", "hpmp_vessel", "skillicon_swordman", "partyframe", "party_face", "result" };
    DUNGEON_LIST DungeonList{};
    if (FAILED(Load_DungeonList(DungeonList)))
        return E_FAIL;
    UISheets.push_back(DungeonList.strMap);
    for (auto& Dungeon : DungeonList.Dungeons)
        UISheets.push_back(Dungeon.strIcon);

    set<string> LoadedSheets;
    for (auto& strName : UISheets)
    {
        if (strName.empty() || !LoadedSheets.insert(strName).second)
            continue;

        if (FAILED(Add_SpriteSheet(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_") + To_Wide(strName), TEXT("../Resources/Sprites/ui/") + To_Wide(strName))))
            return E_FAIL;
    }

    /* For. 소리: Data/sounds.json의 태그 → Sounds/ 아래 파일 (tools/extract_sounds.py가 원작에서 뽑음).
       레벨이 바뀌어도 남는다. 효과음은 메모리에 풀어 두고, 배경음은 재생할 때 파일에서 읽는다(stream) */
    Set_LoadingText(TEXT("Loading Sounds..."));
    /* 소리는 없어도 게임은 된다: 실패하면 알리기만 하고 계속 (읽힌 것은 재생, 없는 태그는 조용히 무시) */
    if (FAILED(CGameInstance::Get().Load_SoundBank(TEXT("../Resources/Data/sounds.json"), "../Resources/Sounds/")))
        OutputDebugStringW(TEXT("[Sound] sounds.json 또는 일부 소리 파일을 읽지 못했습니다\n"));

    /* For. 글꼴 (이름표·알림 문구): tools/make_font.py가 구운 굴림 12px + 검은 테두리 */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_Font"),
        CBitmapFont::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/common/font.png"), TEXT("../Resources/Sprites/common/font.json")))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_DungeonSelect"),
        CDungeonSelect::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_PartyUI"),
        CPartyUI::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_Hud"),
        CHud::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_MonsterHud"),
        CMonsterHud::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_DungeonResult"),
        CDungeonResult::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_ScreenFade"),
        CScreenFade::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    /* For. 데미지 숫자 (모든 필드 레벨 공용): 원작 데미지 폰트 시트 + 오브젝트 */
    if (FAILED(Add_SpriteSheet(iStatic, TEXT("Prototype_Component_SpriteSheet_Common_damagefont"), TEXT("../Resources/Sprites/common/damagefont"))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_DamageFont"),
        CDamageFont::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    /* For. 피격 이펙트 (모든 필드 레벨 공용): 시트 프로토타입을 먼저 등록하고, 오브젝트 원본이 그걸 복제해 표를 만든다 */
    if (FAILED(CEffectTable::Ready_SheetPrototypes(m_pDevice, m_pContext, iStatic, CHitEffect::HIT_EFFECT_OWNER,
        CHitEffect::HIT_EFFECT_DATA, CHitEffect::HIT_EFFECT_SPRITES)))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_HitEffect"),
        CHitEffect::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    return S_OK;
}

HRESULT CLoader::Ready_For_Field(LEVEL eLevel)
{
    const uint32_t iLevel = ETOUI(eLevel);

    /* 무엇을 읽을지는 레벨 데이터가 정한다 (맵, 나오는 몬스터 종류) */
    FIELD_DATA Data{};
    if (FAILED(Load_FieldData(eLevel, Data)))
        return E_FAIL;

    Set_LoadingText(TEXT("Loading Map..."));

    /* For. Prototype_Component_SpriteSheet_Map_<시트>: Resources/Sprites/maps/<시트>.png/.json (레벨 데이터 "layers"에 나온 것만) */
    for (const string& strSheet : Data.Get_SheetNames())
    {
        if (FAILED(Add_SpriteSheet(iLevel, TEXT("Prototype_Component_SpriteSheet_Map_") + To_Wide(strSheet), TEXT("../Resources/Sprites/maps/") + To_Wide(strSheet))))
            return E_FAIL;
    }

    if (!Data.Has_Monsters())       /* 모든 방 기준 */
        return S_OK;

    Set_LoadingText(TEXT("Loading Monsters..."));

    /* For. 몬스터 종류마다: 그림(Prototype_Component_SpriteSheet_Monster_<이름>, Animator_Monster_<이름>, 이펙트 시트) 다음에
       원본 Prototype_GameObject_Monster_<이름> (원본이 데이터·동작 표·이펙트 표를 한 번 읽음 → 이펙트 시트가 먼저 있어야 한다).
       몬스터 종류 = Resources/Sprites/<이름>/ 폴더 */
    set<wstring_t> CommonSheets = { TEXT("monsterdieflash") };      /* 몬스터 공통: 사망 섬광 + 이 레벨 몬스터들의 파편 */
    for (const string& strName : Data.Get_MonsterNames())
    {
        if (FAILED(Ready_Character(iLevel, strName, TEXT("Monster_") + To_Wide(strName), { { TEXT(""), TEXT("body") } })))
            return E_FAIL;

        auto pMonster = CMonster::Create(m_pDevice, m_pContext, strName, iLevel);
        if (!pMonster)
            return E_FAIL;
        if (!pMonster->Get_DeathPieces().empty())
            CommonSheets.insert(pMonster->Get_DeathPieces());

        if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, CMonster::Make_PrototypeTag(strName), move(pMonster))))
            return E_FAIL;
    }

    /* For. Prototype_Component_SpriteSheet_Common_<이름>: Resources/Sprites/common/ */
    for (const wstring_t& strName : CommonSheets)
    {
        if (FAILED(Add_SpriteSheet(iLevel, TEXT("Prototype_Component_SpriteSheet_Common_") + strName, TEXT("../Resources/Sprites/common/") + strName)))
            return E_FAIL;
    }

    /* For. Prototype_GameObject_DeathBurst */

    if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_GameObject_DeathBurst"),
        CDeathBurst::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    return S_OK;
}

unique_ptr<CLoader> CLoader::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eNextLevelID)
{
    auto pInstance = unique_ptr<CLoader>(new CLoader(pDevice, pContext));

    if (FAILED(pInstance->Initialize(eNextLevelID)))
    {
        MSG_BOX("Failed to Created : CLoader");
        return nullptr;
    }

    return pInstance;
}

void CLoader::Free()
{
    WaitForSingleObject(m_hThread, INFINITE);

    CloseHandle(m_hThread);

    DeleteCriticalSection(&m_CriticalSection);
}
