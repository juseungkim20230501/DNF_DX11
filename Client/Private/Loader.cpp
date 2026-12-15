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

HRESULT CLoader::Ready_For_Static()
{
    const uint32_t iStatic = ETOUI(LEVEL::STATIC);

    Set_LoadingText(TEXT("Loading Player..."));

    /* For. Prototype_Component_SpriteSheet_Asura_*, Animator_Asura */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_SpriteSheet_Asura_Body"),
        CSpriteSheet::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/asura/body.png"), TEXT("../Resources/Sprites/asura/body.json")))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_SpriteSheet_Asura_Weapon_B"),
        CSpriteSheet::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/asura/weapon_b.png"), TEXT("../Resources/Sprites/asura/weapon_b.json")))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_SpriteSheet_Asura_Weapon_C"),
        CSpriteSheet::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/asura/weapon_c.png"), TEXT("../Resources/Sprites/asura/weapon_c.json")))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_Animator_Asura"),
        CAnimator::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/asura/anim.json")))))
        return E_FAIL;

    /* For. Prototype_GameObject_Asura, BackGround (배경 오브젝트는 공통, 맵 시트는 레벨마다) */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_Asura"),
        CAsura::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_BackGround"),
        CBackGround::Create(m_pDevice, m_pContext))))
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

        const wstring_t strWide(strName.begin(), strName.end());
        const wstring_t strPrototypeTag = TEXT("Prototype_Component_SpriteSheet_UI_") + strWide;

        const wstring_t strPath = TEXT("../Resources/Sprites/ui/") + strWide;
        if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, strPrototypeTag,
            CSpriteSheet::Create(m_pDevice, m_pContext, (strPath + TEXT(".png")).c_str(), (strPath + TEXT(".json")).c_str()))))
            return E_FAIL;
    }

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

    /* For. 데미지 숫자 (모든 필드 레벨 공용): 원작 데미지 폰트 시트 + 오브젝트 */
    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_Component_SpriteSheet_Common_damagefont"),
        CSpriteSheet::Create(m_pDevice, m_pContext, TEXT("../Resources/Sprites/common/damagefont.png"), TEXT("../Resources/Sprites/common/damagefont.json")))))
        return E_FAIL;

    if (FAILED(CGameInstance::Get().Add_Prototype(iStatic, TEXT("Prototype_GameObject_DamageFont"),
        CDamageFont::Create(m_pDevice, m_pContext))))
        return E_FAIL;

    /* For. 피격 이펙트 (모든 필드 레벨 공용): 프로토타입이 hit_effects.json과 시트를 읽는다 */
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
        const wstring_t strSheetW(strSheet.begin(), strSheet.end());
        const wstring_t strPath = TEXT("../Resources/Sprites/maps/") + strSheetW;
        if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_Component_SpriteSheet_Map_") + strSheetW,
            CSpriteSheet::Create(m_pDevice, m_pContext, (strPath + TEXT(".png")).c_str(), (strPath + TEXT(".json")).c_str()))))
            return E_FAIL;
    }

    if (Data.Monsters.empty())
        return S_OK;

    Set_LoadingText(TEXT("Loading Monsters..."));

    /* For. Prototype_Component_SpriteSheet_Common_<이름>: 몬스터 공통 (사망 섬광 + 이 레벨 몬스터들의 파편). Resources/Sprites/common/ */
    set<wstring_t> CommonSheets = { TEXT("monsterdieflash") };
    for (const string& strName : Data.Get_MonsterNames())
    {
        const string strPieces = CMonster::Read_DeathPieces(strName);
        if (!strPieces.empty())
            CommonSheets.insert(wstring_t(strPieces.begin(), strPieces.end()));
    }

    for (const wstring_t& strName : CommonSheets)
    {
        const wstring_t strPath = TEXT("../Resources/Sprites/common/") + strName;
        if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_Component_SpriteSheet_Common_") + strName,
            CSpriteSheet::Create(m_pDevice, m_pContext, (strPath + TEXT(".png")).c_str(), (strPath + TEXT(".json")).c_str()))))
            return E_FAIL;
    }

    /* For. Prototype_Component_SpriteSheet_Monster_<이름>, Animator_Monster_<이름>
       몬스터 종류 = Resources/Sprites/<이름>/ 폴더. CMonster가 같은 규칙으로 프로토타입 이름을 만든다 */
    for (const string& strName : Data.Get_MonsterNames())
    {
        const wstring_t strNameW(strName.begin(), strName.end());
        const wstring_t strDir = TEXT("../Resources/Sprites/") + strNameW + TEXT("/");
        if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_Component_SpriteSheet_Monster_") + strNameW,
            CSpriteSheet::Create(m_pDevice, m_pContext, (strDir + TEXT("body.png")).c_str(), (strDir + TEXT("body.json")).c_str()))))
            return E_FAIL;

        if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_Component_Animator_Monster_") + strNameW,
            CAnimator::Create(m_pDevice, m_pContext, (strDir + TEXT("anim.json")).c_str()))))
            return E_FAIL;
    }

    /* For. Prototype_GameObject_Monster, DeathBurst */
    if (FAILED(CGameInstance::Get().Add_Prototype(iLevel, TEXT("Prototype_GameObject_Monster"),
        CMonster::Create(m_pDevice, m_pContext))))
        return E_FAIL;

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
