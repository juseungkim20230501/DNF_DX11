#include "Level_Field.h"
#include "Camera_Player.h"

#include "GameInstance.h"
#include "Player.h"
#include "Monster.h"
#include "DeathBurst.h"
#include "DamageFont.h"
#include "HitEffect.h"
#include "BackGround.h"
#include "Level_Loading.h"
#include "DungeonSelect.h"
#include "PartyUI.h"
#include "Hud.h"
#include "MonsterHud.h"
#include "DungeonResult.h"
#include "NetSync.h"
#include "CombatResolver.h"

#include <sstream>


CLevel_Field::CLevel_Field(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CLevel { pDevice, pContext }
{
}

CLevel_Field::~CLevel_Field()
{
}

HRESULT CLevel_Field::Initialize(LEVEL eLevel, LEVEL ePrevLevel)
{
	if (FAILED(__super::Initialize()))
		return E_FAIL;

	m_eLevel = eLevel;
	m_ePrevLevel = ePrevLevel;

	if (FAILED(Load_FieldData(m_eLevel, m_Data)))
		return E_FAIL;

	/* 바닥 범위는 레벨마다 다르다. 캐릭터 이동·넉백이 이 전역 값으로 막힌다 */
	g_fFloorLeft = m_Data.fFloor[0];
	g_fFloorTop = m_Data.fFloor[1];
	g_fFloorRight = m_Data.fFloor[2];
	g_fFloorBottom = m_Data.fFloor[3];
	m_isSkillEnabled = m_Data.isSkillEnabled;
	CNetSync::Get().Enter_Level(static_cast<uint8_t>(m_eLevel), m_Data.eInstance);		/* 몬스터 방장을 정하는 "이 레벨에 있던 시간"의 시작점 */

	if (FAILED(Ready_Camera()))
		return E_FAIL;

	if (FAILED(Ready_Layer_BackGround(TEXT("Layer_BackGround"))))
		return E_FAIL;

	if (FAILED(Ready_Layer_UI(TEXT("Layer_UI"))))
		return E_FAIL;

	if (FAILED(Ready_Layer_Effect(TEXT("Layer_Effect"))))
		return E_FAIL;

	if (FAILED(Ready_Layer_Monster(TEXT("Layer_Monster"))))
		return E_FAIL;

	if (FAILED(Ready_Layer_Player(TEXT("Layer_Player"))))
		return E_FAIL;

	/* 판정·네트워크 모듈: 레벨이 가진 캐릭터 목록과 UI를 같이 쓴다 */
	m_Network.Bind(&m_Actors, [this](uint32_t iPlayerID, const float3_t& vPosition, f32_t fDir)
		{ return Add_Player(false, iPlayerID, vPosition, fDir); });

	CCombatResolver::COMBAT_BINDINGS Bindings{};
	Bindings.pActors = &m_Actors;
	Bindings.pNetwork = &m_Network;
	Bindings.pDamageFont = m_pDamageFont;
	Bindings.pHitEffect = m_pHitEffect;
	Bindings.pMonsterHud = m_pMonsterHud;
	m_Combat.Bind(Bindings);

	/* 카메라가 로컬 플레이어를 따라간다 (처음에는 가운데) */
	m_pCamera->Set_Target(m_Actors.Get_LocalPlayer());

	return S_OK;
}

void CLevel_Field::Update(f32_t fTimeDelta)
{
	m_fTimeDelta = fTimeDelta;
	if (!m_isCleared)
		m_fPlayTime += fTimeDelta;

	__super::Update(fTimeDelta);

	/* 레벨 Update는 오브젝트 Update·Late_Update 뒤에 불린다 → 이번 프레임 위치·애니메이션 프레임 기준으로 판정 */
	Remove_DeadMonsters();
	m_Network.Sync_RemotePlayers(fTimeDelta);	/* 원격 플레이어 생성·삭제·위치 적용 */
	if (m_iSelectedPlayer >= m_Actors.Players.size())
		m_iSelectedPlayer = m_Actors.iLocalPlayer;
	m_Network.Sync_Monsters(fTimeDelta);		/* 몬스터 방장이 아니면 받은 몬스터 상태 적용 */
	m_Combat.Update(fTimeDelta);				/* 판정 모으기 + 결과 적용 */
	Check_Clear(fTimeDelta);
	Update_DungeonSelect();
	Check_DungeonEnter();
	Check_Portals();
	Forward_CameraShake();
	Update_PartyUI();
	m_Network.Send_LocalState();				/* 이번 프레임 결과(위치·클립)를 보낸다 (초당 20번으로 제한) */
	m_Network.Send_MonsterState();				/* 몬스터 방장이면 몬스터 상태도 */

	/* 레벨 바꾸기는 맨 마지막: Change_Level이 이 레벨 객체를 지우므로 이후 멤버를 건드리면 안 된다.
	   이번 프레임에 렌더러에 올라간 오브젝트는 렌더 목록의 shared_ptr로 이 프레임까지 살아 있다 */
	if (LEVEL::END != m_eNextLevel)
	{
		const LEVEL eNext = m_eNextLevel, eFrom = m_eLevel;
		CGameInstance::Get().Change_Level(ETOUI(LEVEL::LOADING), CLevel_Loading::Create(m_pDevice, m_pContext, eNext, eFrom));
		return;
	}
}

HRESULT CLevel_Field::Render()
{
	if (FAILED(__super::Render()))
		return E_FAIL;


#ifdef USE_IMGUI
	/* 개발 도구 (Level_Field_Debug.cpp). 배포(Release) 빌드에는 없다 */
	Update_DebugTitle();
	Render_Panel_Debug();
	Render_Panel_Animation();
	Render_Panel_QuickSlot();
	Render_Panel_Map();
	Render_Boxes();
#endif

	return S_OK;
}

HRESULT CLevel_Field::Ready_Camera()
{
	/* 카메라를 먼저 만든다: 만드는 순간 뷰·투영·픽셀 화면이 이 레벨 값으로 정해져서, 뒤에 만드는 UI가 화면 크기를 바로 읽을 수 있다.
	   대상(로컬 플레이어)은 플레이어를 만든 뒤 Set_Target */
	CCamera::CAMERA_DESC Desc{};
	Desc.vScreenSize = float2_t(static_cast<f32_t>(g_iWinSizeX), static_cast<f32_t>(g_iWinSizeY));
	Desc.fZoom = g_fDefaultZoom;
	Desc.fMapLeft = 0.f;
	Desc.fMapRight = m_Data.fWidth;

	shared_ptr<CGameObject> pCamera = { nullptr };
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_Camera_Player"),
		ETOUI(m_eLevel), TEXT("Layer_Camera"), &Desc, &pCamera)))
		return E_FAIL;
	m_pCamera = static_pointer_cast<CCamera_Player>(pCamera);

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_BackGround(const wstring_t& strLayerTag)
{
	/* 배경 오브젝트 프로토타입은 STATIC, 맵 시트는 이 레벨에 로드돼 있다 */
	CBackGround::BACKGROUND_DESC Desc{};
	Desc.iLevel = ETOUI(m_eLevel);
	Desc.pData = &m_Data;

	shared_ptr<CGameObject> pGameObject = { nullptr };
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_BackGround"),
		ETOUI(m_eLevel), strLayerTag, &Desc, &pGameObject)))
		return E_FAIL;

	m_pBackGround = static_pointer_cast<CBackGround>(pGameObject);

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_UI(const wstring_t& strLayerTag)
{
	/* 내 HUD → 파티 UI 순서 (나중에 넣은 것이 위에 그려짐: 초대 창이 HUD를 덮는다) */
	shared_ptr<CGameObject> pGameObject = { nullptr };
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_Hud"),
		ETOUI(m_eLevel), strLayerTag, nullptr, &pGameObject)))
		return E_FAIL;
	m_pHud = static_pointer_cast<CHud>(pGameObject);

	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_MonsterHud"),
		ETOUI(m_eLevel), strLayerTag, nullptr, &pGameObject)))
		return E_FAIL;
	m_pMonsterHud = static_pointer_cast<CMonsterHud>(pGameObject);

	if (!m_Data.Monsters.empty())
	{
		if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_DungeonResult"),
			ETOUI(m_eLevel), strLayerTag, nullptr, &pGameObject)))
			return E_FAIL;
		m_pResult = static_pointer_cast<CDungeonResult>(pGameObject);
	}

	/* 파티 UI: 모든 필드 레벨 (초대·알림은 어디서든 받는다) */
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_PartyUI"),
		ETOUI(m_eLevel), strLayerTag, nullptr, &pGameObject)))
		return E_FAIL;
	m_pPartyUI = static_pointer_cast<CPartyUI>(pGameObject);

	/* 던전 선택 창을 여는 포탈이 있는 레벨만 */
	const bool_t isNeeded = any_of(m_Data.Portals.begin(), m_Data.Portals.end(),
		[](const PORTAL_DESC& Portal) { return "dungeon_select" == Portal.strUI; });
	if (!isNeeded)
		return S_OK;

	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_DungeonSelect"),
		ETOUI(m_eLevel), strLayerTag, nullptr, &pGameObject)))
		return E_FAIL;

	m_pDungeonSelect = static_pointer_cast<CDungeonSelect>(pGameObject);

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Effect(const wstring_t& strLayerTag)
{
	/* 데미지 숫자: 프로토타입·시트는 STATIC, 오브젝트는 이 레벨 레이어 (레벨을 떠나면 같이 지워진다) */
	CDamageFont::DAMAGEFONT_DESC Desc{};
	Desc.iLevel = ETOUI(LEVEL::STATIC);

	shared_ptr<CGameObject> pGameObject = { nullptr };
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_DamageFont"),
		ETOUI(m_eLevel), strLayerTag, &Desc, &pGameObject)))
		return E_FAIL;

	m_pDamageFont = static_pointer_cast<CDamageFont>(pGameObject);

	/* 피격 이펙트: 데미지 숫자와 같은 방식 */
	CHitEffect::HITEFFECT_DESC HitDesc{};
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_HitEffect"),
		ETOUI(m_eLevel), strLayerTag, &HitDesc, &pGameObject)))
		return E_FAIL;

	m_pHitEffect = static_pointer_cast<CHitEffect>(pGameObject);

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Monster(const wstring_t& strLayerTag)
{
	/* 종류 이름 + 위치 = 레벨 데이터 "monsters" */
	for (auto& Spawn : m_Data.Monsters)
	{
		CMonster::MONSTER_DESC Desc{};
		Desc.vPosition = Spawn.vPosition;
		Desc.fDir = -1.f;

		shared_ptr<CGameObject> pGameObject = { nullptr };

		if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(m_eLevel), CMonster::Make_PrototypeTag(Spawn.strName),
			ETOUI(m_eLevel), strLayerTag, &Desc, &pGameObject)))
			return E_FAIL;

		/* AI 대상 = 레벨의 플레이어 목록 (가리키기만 하므로 목록이 나중에 채워져도 된다) */
		static_pointer_cast<CMonster>(pGameObject)->Set_Targets(&m_Actors.PlayerActors);
		/* 네트워크 번호 = 표 안 순서. 모든 클라가 같은 레벨 데이터로 만들므로 같은 몬스터는 같은 번호 */
		static_pointer_cast<CMonster>(pGameObject)->Set_NetID(static_cast<uint8_t>(m_Actors.Monsters.size()));
		m_Actors.Monsters.push_back(static_pointer_cast<CActor>(pGameObject));
	}

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Player(const wstring_t& strLayerTag)
{
	/* 처음에는 로컬(키보드) 플레이어 하나만. 원격 플레이어는 같은 레벨에 있는 파티원이 생기면 Sync_RemotePlayers가 만든다.
	   시작 위치 = 레벨 데이터 "spawns"에서 이전 레벨 이름으로 찾는다 (엘븐가드로 돌아오면 던전 입구 앞) */
	if (!Add_Player(true, 0, m_Data.Get_Spawn(m_ePrevLevel), 1.f))
		return E_FAIL;

	m_Actors.iLocalPlayer = 0;
	m_iSelectedPlayer = m_Actors.iLocalPlayer;

	return S_OK;
}

shared_ptr<CPlayer> CLevel_Field::Add_Player(bool_t isLocal, uint32_t iPlayerID, const float3_t& vPosition, f32_t fDir)
{
	CPlayer::PLAYER_DESC Desc{};
	Desc.vPosition = vPosition;
	Desc.fDir = fDir;
	Desc.iPlayerID = iPlayerID;		/* 로컬 0, 원격 = 네트워크 ID (1부터) */
	Desc.isLocal = isLocal;

	shared_ptr<CGameObject> pGameObject = { nullptr };
	if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), TEXT("Prototype_GameObject_Asura"),
		ETOUI(m_eLevel), TEXT("Layer_Player"), &Desc, &pGameObject)))
		return nullptr;

	auto pPlayer = static_pointer_cast<CPlayer>(pGameObject);
	pPlayer->Set_SkillEnabled(m_isSkillEnabled);

	m_Actors.Players.push_back(pPlayer);
	m_Actors.PlayerActors.push_back(pPlayer);		/* 몬스터 AI가 노리는 대상 (원격 포함) */
	return pPlayer;
}

shared_ptr<CPlayer> CLevel_Field::Get_SelectedPlayer() const
{
	return m_iSelectedPlayer < m_Actors.Players.size() ? m_Actors.Players[m_iSelectedPlayer] : nullptr;
}

void CLevel_Field::Remove_DeadMonsters()
{
	/* 사라진 몬스터(Set_Dead → 레이어가 이미 뺌)를 레벨 목록과 깜빡임에서도 뺀다. 여기서 마지막 shared_ptr이 놓여 해제된다.
	   주의: 플레이어의 m_HitRecords에 남은 포인터는 비교만 하므로 해제돼도 안전 (동작이 바뀌면 비워진다) */
	for (auto iter = m_Actors.Monsters.begin(); iter != m_Actors.Monsters.end();)
	{
		if ((*iter)->Is_Dead())
		{
			/* 파편 연출: 몸 높이 중간에서, 날아가던 방향(= 맞은 쪽이 보던 방향의 반대)으로 */
			auto pMonster = static_pointer_cast<CMonster>(*iter);
			if (!pMonster->Get_DeathPieces().empty() && !pMonster->Is_SkipBurst())
			{
				CDeathBurst::DEATHBURST_DESC Desc{};
				Desc.vPosition = pMonster->Get_Position();
				Desc.vPosition.z += pMonster->Get_HurtBoxDesc().fHeight * 0.4f;
				Desc.strPieces = pMonster->Get_DeathPieces();
				Desc.iCount = pMonster->Get_DeathPieceCount();
				Desc.fDir = -pMonster->Get_Dir();
				Desc.iLevel = ETOUI(m_eLevel);
				CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(m_eLevel), TEXT("Prototype_GameObject_DeathBurst"),
					ETOUI(m_eLevel), TEXT("Layer_Effect"), &Desc);
			}

			m_Combat.Forget(iter->get());
			iter = m_Actors.Monsters.erase(iter);
		}
		else
			++iter;
	}
}

void CLevel_Field::Check_Portals()
{
	/* 로컬 플레이어 발(x, y깊이)이 포탈 바닥 영역 안이면 이동. 점프 중(z > 0)이나 죽은 상태에서는 안 탄다 */
	const shared_ptr<CPlayer> pPlayer = m_Actors.Get_LocalPlayer();
	if (m_isCleared || LEVEL::END != m_eNextLevel || !pPlayer || !pPlayer->Is_Alive())
		return;

	const float3_t vPos = pPlayer->Get_Position();
	if (vPos.z > 0.f)
		return;

	bool_t isInUIPortal = false;
	for (auto& Portal : m_Data.Portals)
	{
		const bool_t isInside = vPos.x >= Portal.fBox[0] && vPos.y >= Portal.fBox[1] && vPos.x <= Portal.fBox[2] && vPos.y <= Portal.fBox[3];
		if (!isInside)
			continue;

		/* 창을 여는 포탈: 바로 이동하지 않고 창을 연다 (닫은 뒤 포탈 안에 서 있으면 다시 안 열림) */
		if (!Portal.strUI.empty())
		{
			isInUIPortal = true;
			/* 던전 입구는 파티장(또는 혼자)만 반응. 파티원은 파티장이 입장할 때 같이 끌려간다 */
			if ("dungeon_select" == Portal.strUI && m_pDungeonSelect && !m_pDungeonSelect->Is_Open() && !m_isPortalUILocked && CNetSync::Get().Is_PartyLeader())
			{
				m_pDungeonSelect->Open();
				pPlayer->Set_InputBlocked(true);
				m_isPortalUILocked = true;
			}
			continue;
		}

		if (LEVEL::END != Portal.eTo)
		{
			m_eNextLevel = Portal.eTo;
			return;
		}
	}

	if (!isInUIPortal && !(m_pDungeonSelect && m_pDungeonSelect->Is_Open()))
		m_isPortalUILocked = false;
}

void CLevel_Field::Update_DungeonSelect()
{
	if (!m_pDungeonSelect || !m_pDungeonSelect->Is_Open())
		return;

	const CDungeonSelect::RESULT eResult = m_pDungeonSelect->Get_Result();
	if (CDungeonSelect::RESULT::NONE == eResult)
		return;

	/* 바로 이동하지 않고 서버에 요청 → 서버가 파티원 전원(나 포함)에게 알림 → Check_DungeonEnter에서 모두 같이 이동.
	   오프라인이면 CNetSync가 바로 나에게 알림을 넣는다 */
	if (CDungeonSelect::RESULT::ENTER == eResult)
		CNetSync::Get().Request_DungeonEnter(m_pDungeonSelect->Get_SelectedDungeon()->strLevelFile);

	m_pDungeonSelect->Close();
	if (auto pLocal = m_Actors.Get_LocalPlayer())
		pLocal->Set_InputBlocked(false);
}

void CLevel_Field::Update_PartyUI()
{
	if (m_pHud)
		m_pHud->Set_Player(m_Actors.Get_LocalPlayer());
	if (!m_pPartyUI)
		return;

	CNetSync& Net = CNetSync::Get();
	const float2_t vCam = m_pCamera->Get_Camera().Get_SnappedPos();		/* UI 픽셀 = 월드 - 카메라 (1배 렌더 타깃) */

	vector<CPartyUI::PICK_TARGET> Targets;
	vector<CPartyUI::NAME_TAG> NameTags;
	for (auto& pPlayer : m_Actors.Players)
	{
		const float3_t vPos = pPlayer->Get_Position();
		const uint16_t iID = static_cast<uint16_t>(pPlayer->Get_PlayerID());

		/* 이름표: 나 = 흰색, 파티원 = 연두, 그 밖 = 회색 (이름이 없으면 오프라인 나 → 안 그림) */
		CPartyUI::NAME_TAG Tag;
		Tag.strName = pPlayer->Is_Local() ? Net.Get_MyName() : Net.Get_Name(iID);
		if (pPlayer->Is_Local() && Tag.strName.empty() && Net.Is_Online())
			Tag.strName = Net.Get_Name(Net.Get_MyID());
		/* 머리 위: 얼굴 가운데 x, 글자 아랫면이 머리끝보다 NAME_TAG_GAP 위 (글자 위치 = 왼쪽 위 기준이라 줄 높이만큼 더 올림) */
		const float2_t vHead = pPlayer->Get_HeadTop();
		Tag.vPos = float2_t(vHead.x, vHead.y - NAME_TAG_GAP - m_pPartyUI->Get_LineHeight());
		Tag.vColor = pPlayer->Is_Local() ? float4_t(1.f, 1.f, 1.f, 1.f)
			: Net.Is_PartyMember(iID) ? float4_t(0.55f, 1.f, 0.55f, 1.f) : float4_t(0.85f, 0.85f, 0.85f, 1.f);
		if (!Tag.strName.empty())
			NameTags.push_back(std::move(Tag));

		/* 클릭 영역 = 피격 박스를 화면에 세운 사각형 (x 폭 × 발밑에서 키까지) */
		if (pPlayer->Is_Local())
			continue;
		const BOX3 Box = pPlayer->Get_HurtBox();
		CPartyUI::PICK_TARGET Target;
		Target.iID = iID;
		Target.vRect = float4_t(Box.vMin.x - vCam.x, vPos.y - Box.vMax.z - vCam.y, Box.vMax.x - vCam.x, vPos.y - Box.vMin.z - vCam.y);
		Targets.push_back(Target);
	}

	/* 메뉴는 다른 사람이 보이는 공용 장소에서만, 던전 선택 창이 열려 있지 않을 때 */
	const bool_t isMenuEnabled = (NET_INSTANCE::SHARED == m_Data.eInstance) && !(m_pDungeonSelect && m_pDungeonSelect->Is_Open());
	m_pPartyUI->Set_Targets(std::move(Targets), std::move(NameTags), isMenuEnabled);
}

void CLevel_Field::Check_DungeonEnter()
{
	/* 파티장이 던전에 들어감 → 어디에 있든(세리아 방 포함) 같이 이동.
	   로딩 중에 받았으면 CNetSync에 남아 있다가 다음 필드 레벨이 시작하자마자 이동한다 */
	string strLevelFile;
	if (!CNetSync::Get().Pop_DungeonEnter(strLevelFile))
		return;

	if (m_pDungeonSelect && m_pDungeonSelect->Is_Open())
	{
		m_pDungeonSelect->Close();
		if (auto pLocal = m_Actors.Get_LocalPlayer())
			pLocal->Set_InputBlocked(false);
	}

	/* 로더·던전 레벨이 읽을 값 (레벨이 바뀌기 전, 메인 스레드에서 씀) */
	g_tDungeonRequest.strLevelFile = strLevelFile;
	m_eNextLevel = LEVEL::DUNGEON;
}

void CLevel_Field::Check_Clear(f32_t fTimeDelta)
{
	/* 몬스터가 나오는 레벨에서 다 잡으면 클리어 → 잠시 뒤 데이터의 "clear_to"(던전 = 엘븐가드)로. 없으면 들어오기 전 맵.
	   파티원은 세리아 방에서 끌려왔어도 던전 입구가 있는 엘븐가드로 돌아간다 (원작과 같음) */
	if (m_Data.Monsters.empty())
		return;

	if (!m_isCleared)
	{
		if (!m_Actors.Monsters.empty())
			return;

		m_isCleared = true;
		m_fClearTimer = CLEAR_RETURN_TIME;

		/* 결과창: 내 기록을 파티원에게 보내고 창을 연다. 캐릭터는 그 자리에 멈춤 */
		CNetSync::DUNGEON_RESULT Mine;
		Mine.iID = CNetSync::Get().Get_MyID();
		Mine.fTime = m_fPlayTime;
		Mine.iDamage = m_Combat.Get_Stats().iDealtDamage;
		Mine.iHits = m_Combat.Get_Stats().iDealtHits;
		Mine.iTaken = m_Combat.Get_Stats().iTakenDamage;
		CNetSync::Get().Send_DungeonResult(Mine);
		if (m_pResult)
			m_pResult->Open(Mine, CLEAR_RETURN_TIME);
		if (auto pLocal = m_Actors.Get_LocalPlayer())
			pLocal->Set_InputBlocked(true);
		return;
	}

	/* 파티원 기록이 오는 대로 결과창에 추가 (늦게 깬 사람 것도) */
	vector<CNetSync::DUNGEON_RESULT> Results;
	CNetSync::Get().Pop_DungeonResults(Results);
	if (m_pResult)
		for (auto& Result : Results)
			m_pResult->Add_Result(Result);

	m_fClearTimer -= fTimeDelta;
	const bool_t isDone = m_pResult ? m_pResult->Is_Done() : (m_fClearTimer <= 0.f);
	if (!isDone || LEVEL::END != m_eNextLevel)
		return;

	if (LEVEL::END != m_Data.eClearTo)
		m_eNextLevel = m_Data.eClearTo;
	else
		m_eNextLevel = Is_FieldLevel(m_ePrevLevel) && m_ePrevLevel != m_eLevel ? m_ePrevLevel : LEVEL::END;
}

void CLevel_Field::Forward_CameraShake()
{
	/* 따라가기·흔들림 진행·파이프라인 반영은 카메라 객체(CCamera_Player::Late_Update)가 한다.
	   레벨은 액터가 이번 프레임에 요청한 흔들림(내려찍기 충격 등)만 넘긴다 → 다음 프레임부터 흔들림 */
	f32_t fStrength = {}, fTime = {};
	for (auto& pMonster : m_Actors.Monsters)
	{
		if (pMonster->Pop_CameraShake(fStrength, fTime))
			m_pCamera->Shake(fStrength, fTime);
	}
	for (auto& pPlayer : m_Actors.Players)
	{
		if (pPlayer->Pop_CameraShake(fStrength, fTime))
			m_pCamera->Shake(fStrength, fTime);
	}
}

unique_ptr<CLevel_Field> CLevel_Field::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eLevel, LEVEL ePrevLevel)
{
	auto pInstance = unique_ptr<CLevel_Field>(new CLevel_Field(pDevice, pContext));

	if (FAILED(pInstance->Initialize(eLevel, ePrevLevel)))
	{
		MSG_BOX("Failed to Created : CLevel_Field");
		return nullptr;
	}

	return pInstance;
}
