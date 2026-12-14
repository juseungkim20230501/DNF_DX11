#include "Level_Field.h"

#include "GameInstance.h"
#include "Player.h"
#include "Monster.h"
#include "DeathBurst.h"
#include "DamageFont.h"
#include "BackGround.h"
#include "Level_Loading.h"
#include "DungeonSelect.h"
#include "NetSync.h"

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

	/* 몬스터 AI 대상 = 방의 플레이어 전원 (원격 포함, 가장 가까운 쪽을 노린다) */
	for (auto& pPlayer : m_Players)
		m_PlayerActors.push_back(pPlayer);

	/* 카메라: 맵 폭으로 막고, 처음에는 로컬 플레이어가 가운데 오게 */
	m_Camera.fMapLeft = 0.f;
	m_Camera.fMapRight = m_Data.fWidth;
	if (m_iLocalPlayer < m_Players.size())
		m_Camera.Snap(m_Players[m_iLocalPlayer]->Get_Position().x);
	else
		m_Camera.Clamp();
	Update_Camera();

	return S_OK;
}

void CLevel_Field::Update(f32_t fTimeDelta)
{
	m_fTimeDelta = fTimeDelta;

	__super::Update(fTimeDelta);

	/* 레벨 Update는 오브젝트 Update·Late_Update 뒤에 불린다 → 이번 프레임 위치·애니메이션 프레임 기준으로 판정 */
	Remove_DeadMonsters();
	Check_Hits(fTimeDelta);
	Check_Clear(fTimeDelta);
	Update_DungeonSelect();
	Check_Portals();
	Update_Camera();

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

#ifdef _DEBUG
	/* 자동 테스트가 창 제목으로 레벨·로컬 플레이어 위치를 확인한다 */
	string strTitle = string("DNF - ") + Get_LevelName(m_eLevel);
	if (m_iLocalPlayer < m_Players.size())
	{
		const float3_t vPos = m_Players[m_iLocalPlayer]->Get_Position();
		strTitle += " (" + to_string(static_cast<int32_t>(vPos.x)) + ", " + to_string(static_cast<int32_t>(vPos.y)) + ")";
		strTitle += " cam " + to_string(static_cast<int32_t>(m_Camera.Get_SnappedPos().x));
	}
	if (CNetSync::Get().Is_Online())
		strTitle += " net #" + to_string(CNetSync::Get().Get_MyID()) + " +" + to_string(CNetSync::Get().Get_Members().size());
	SetWindowTextA(g_hWnd, strTitle.c_str());
#endif

#ifdef USE_IMGUI
	/* 개발 도구 (Level_Field_Debug.cpp). 배포(Release) 빌드에는 없다 */
	Render_Panel_Debug();
	Render_Panel_Animation();
	Render_Panel_QuickSlot();
	Render_Panel_Map();
	Render_Boxes();
	Render_ClearText();
#endif

	return S_OK;
}

HRESULT CLevel_Field::Ready_Camera()
{
	/* 2D 월드 좌표계: 좌상단 (0, 0), 오른쪽 +x, 아래쪽 +y (월드 픽셀). 투영은 Update_Camera가 배율에 맞춰 정한다 */
	m_Camera.fScreenWidth = static_cast<f32_t>(g_iWinSizeX);
	m_Camera.fScreenHeight = static_cast<f32_t>(g_iWinSizeY);
	m_Camera.fZoom = g_fDefaultZoom;
	CGameInstance::Get().Set_Transform(D3DTS::VIEW, XMMatrixIdentity());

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
	/* 던전 선택 창을 여는 포탈이 있는 레벨만 */
	const bool_t isNeeded = any_of(m_Data.Portals.begin(), m_Data.Portals.end(),
		[](const PORTAL_DESC& Portal) { return "dungeon_select" == Portal.strUI; });
	if (!isNeeded)
		return S_OK;

	shared_ptr<CGameObject> pGameObject = { nullptr };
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

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Monster(const wstring_t& strLayerTag)
{
	/* 종류 이름 + 위치 = 레벨 데이터 "monsters" */
	for (auto& Spawn : m_Data.Monsters)
	{
		CMonster::MONSTER_DESC Desc{};
		Desc.strName = Spawn.strName;
		Desc.iLevel = ETOUI(m_eLevel);
		Desc.vPosition = Spawn.vPosition;
		Desc.fDir = -1.f;

		shared_ptr<CGameObject> pGameObject = { nullptr };

		if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(m_eLevel), TEXT("Prototype_GameObject_Monster"),
			ETOUI(m_eLevel), strLayerTag, &Desc, &pGameObject)))
			return E_FAIL;

		/* AI 대상 = 레벨의 플레이어 목록 (가리키기만 하므로 목록이 나중에 채워져도 된다) */
		static_pointer_cast<CMonster>(pGameObject)->Set_Targets(&m_PlayerActors);
		m_Monsters.push_back(static_pointer_cast<CActor>(pGameObject));
	}

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Player(const wstring_t& strLayerTag)
{
	/* 0번: 로컬(키보드), 1번: 원격 자리 확인용 (입력 없음, 네트워크 단계에서 패킷이 채운다) */
	struct SPAWN { const tchar_t* pPrototypeTag; float3_t vPosition; bool_t isLocal; };
	/* 시작 위치 = 레벨 데이터 "spawns"에서 이전 레벨 이름으로 찾는다 (엘븐가드로 돌아오면 던전 입구 앞) */
	const float3_t vSpawn = m_Data.Get_Spawn(m_ePrevLevel);
	const SPAWN Spawns[] = {
		{ TEXT("Prototype_GameObject_Asura"), vSpawn, true },
		{ TEXT("Prototype_GameObject_Asura"), float3_t(vSpawn.x - 60.f, max(vSpawn.y - 40.f, g_fFloorTop), 0.f), false },
	};

	for (uint32_t i = 0; i < size(Spawns); ++i)
	{
		CPlayer::PLAYER_DESC Desc{};
		Desc.vPosition = Spawns[i].vPosition;
		Desc.fDir = 1.f;
		Desc.iPlayerID = i;
		Desc.isLocal = Spawns[i].isLocal;

		shared_ptr<CGameObject> pGameObject = { nullptr };

		if (FAILED(CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(LEVEL::STATIC), Spawns[i].pPrototypeTag,
			ETOUI(m_eLevel), strLayerTag, &Desc, &pGameObject)))
			return E_FAIL;

		auto pPlayer = static_pointer_cast<CPlayer>(pGameObject);
		pPlayer->Set_SkillEnabled(m_isSkillEnabled);

		if (Spawns[i].isLocal)
			m_iLocalPlayer = i;

		m_Players.push_back(pPlayer);
	}

	m_iSelectedPlayer = m_iLocalPlayer;

	return S_OK;
}

shared_ptr<CPlayer> CLevel_Field::Get_SelectedPlayer() const
{
	return m_iSelectedPlayer < m_Players.size() ? m_Players[m_iSelectedPlayer] : nullptr;
}

void CLevel_Field::Remove_DeadMonsters()
{
	/* 사라진 몬스터(Set_Dead → 레이어가 이미 뺌)를 레벨 목록과 깜빡임에서도 뺀다. 여기서 마지막 shared_ptr이 놓여 해제된다.
	   주의: 플레이어의 m_HitRecords에 남은 포인터는 비교만 하므로 해제돼도 안전 (동작이 바뀌면 비워진다) */
	for (auto iter = m_Monsters.begin(); iter != m_Monsters.end();)
	{
		if ((*iter)->Is_Dead())
		{
			/* 파편 연출: 몸 높이 중간에서, 날아가던 방향(= 맞은 쪽이 보던 방향의 반대)으로 */
			auto pMonster = static_pointer_cast<CMonster>(*iter);
			if (!pMonster->Get_DeathPieces().empty())
			{
				CDeathBurst::DEATHBURST_DESC Desc{};
				Desc.vPosition = pMonster->Get_Position();
				Desc.vPosition.z += pMonster->Get_HurtBoxDesc().fHeight * 0.4f;
				Desc.strPieces = pMonster->Get_DeathPieces();
				Desc.iCount = pMonster->Get_DeathPieceCount();
				Desc.fDir = -pMonster->Get_Dir();
				Desc.iSeed = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pMonster.get()) >> 4) ^ m_iHitCount;
				Desc.iLevel = ETOUI(m_eLevel);
				CGameInstance::Get().Add_GameObject_to_Layer(ETOUI(m_eLevel), TEXT("Prototype_GameObject_DeathBurst"),
					ETOUI(m_eLevel), TEXT("Layer_Effect"), &Desc);
			}

			m_HitFlash.erase(iter->get());
			iter = m_Monsters.erase(iter);
		}
		else
			++iter;
	}
}

void CLevel_Field::Check_Hits(f32_t fTimeDelta)
{
	for (auto iter = m_HitFlash.begin(); iter != m_HitFlash.end();)
	{
		iter->second -= fTimeDelta;
		iter = (iter->second <= 0.f) ? m_HitFlash.erase(iter) : next(iter);
	}

	/* 판정은 각 클라가 자기 플레이어에 관한 것만 한다 (네트워크: 판정한 클라가 결과를 보낸다)
	   - 로컬 플레이어의 공격 → 몬스터
	   - 몬스터의 공격 → 로컬 플레이어 (원격 플레이어가 맞는 건 그 플레이어의 클라가 판정) */
	vector<CActor::HIT_EVENT> Events;
	vector<shared_ptr<CActor>> LocalPlayers;
	for (auto& pPlayer : m_Players)
	{
		if (!pPlayer->Is_Local())
			continue;
		pPlayer->Check_Hits(m_Monsters, Events);
		LocalPlayers.push_back(pPlayer);
	}
	for (auto& pMonster : m_Monsters)
		pMonster->Check_Hits(LocalPlayers, Events);

	for (auto& Event : Events)
	{
		/* 반응 적용: 맞은 쪽 = 경직 + 히트스톱(떨림), 때린 쪽 = 같은 시간 히트스톱.
		   한 프레임에 여러 대상을 맞혀도 때린 쪽은 가장 긴 값 한 번만 멈춘다 (Apply_HitStop이 max) */
		HIT_REACTION tReaction{};
		tReaction.fStun = Event.fStun;
		tReaction.fHitStop = Event.fHitStop;
		tReaction.fPush = Event.fPush;
		tReaction.fLaunch = Event.fLaunch;
		const bool_t isPlayerHit = (m_Monsters.end() == find_if(m_Monsters.begin(), m_Monsters.end(),
			[&](const shared_ptr<CActor>& pMonster) { return pMonster.get() == Event.pTarget; }));

		tReaction.iDamage = Event.iDamage;
		tReaction.fAttackerDir = Event.fDir;
		if (Event.pHit)
		{
			tReaction.fBlackout = Event.pHit->fBlackout;
			tReaction.fFreeze = Event.pHit->fFreeze;
			tReaction.fHold = Event.pHit->fHold;
			tReaction.fHoldHeight = Event.pHit->fHoldHeight;
			tReaction.isSuperHold = Event.pHit->isSuperHold;
			if (tReaction.fFreeze > 0.f && !Event.pHit->strFreezeEffect.empty())
			{
				CEffectTable& Effects = Event.pAttacker->Get_EffectTable();
				tReaction.pFreezeBack = Effects.Find(Event.pHit->strFreezeEffect + "_back");
				tReaction.pFreezeFront = Effects.Find(Event.pHit->strFreezeEffect + "_front");
				tReaction.pFreezeBreak = Effects.Find(Event.pHit->strFreezeEffect + "_break");
			}
		}

		/* 데미지 숫자: 맞은 쪽 피격 박스 위 (반응으로 박스가 낮아지기 전 위치) */
		if (m_pDamageFont)
		{
			const BOX3 tHurt = Event.pTarget->Get_HurtBox();
			const float3_t vHead((tHurt.vMin.x + tHurt.vMax.x) * 0.5f, Event.pTarget->Get_Position().y, tHurt.vMax.z + 10.f);
			m_pDamageFont->Add(vHead, tReaction.iDamage, isPlayerHit ? CDamageFont::STYLE::PLAYER : CDamageFont::STYLE::MONSTER, Event.pTarget);
		}

		Event.pTarget->Take_Hit(tReaction);
		if (!Event.isProjectile)
			Event.pAttacker->Apply_HitStop(Event.fHitStop);

		m_HitFlash[Event.pTarget] = 0.2f;
		char szLog[128] = {};
		sprintf_s(szLog, "#%u %s hit%u f%u -> %s -%d (HP %d)%s", ++m_iHitCount, Event.strAction.c_str(), Event.iHit, Event.iFrame,
			isPlayerHit ? "player" : "monster", tReaction.iDamage, Event.pTarget->Get_HP(), Event.pTarget->Is_Alive() ? "" : " KO");
		m_HitLog.push_front(szLog);
		if (m_HitLog.size() > 6)
			m_HitLog.pop_back();
	}
}

void CLevel_Field::Check_Portals()
{
	if (m_isCleared || LEVEL::END != m_eNextLevel || m_iLocalPlayer >= m_Players.size())
		return;

	/* 로컬 플레이어 발(x, y깊이)이 포탈 바닥 영역 안이면 이동. 점프 중(z > 0)이나 죽은 상태에서는 안 탄다 */
	const auto& pPlayer = m_Players[m_iLocalPlayer];
	if (!pPlayer->Is_Alive())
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
			if ("dungeon_select" == Portal.strUI && m_pDungeonSelect && !m_pDungeonSelect->Is_Open() && !m_isPortalUILocked)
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

	if (CDungeonSelect::RESULT::ENTER == eResult)
	{
		/* 로더·던전 레벨이 읽을 값 (레벨이 바뀌기 전, 메인 스레드에서 씀) */
		g_tDungeonRequest.strLevelFile = m_pDungeonSelect->Get_SelectedDungeon()->strLevelFile;
		m_eNextLevel = LEVEL::DUNGEON;
	}

	m_pDungeonSelect->Close();
	if (m_iLocalPlayer < m_Players.size())
		m_Players[m_iLocalPlayer]->Set_InputBlocked(false);
}

void CLevel_Field::Check_Clear(f32_t fTimeDelta)
{
	/* 몬스터가 나오는 레벨에서 다 잡으면 클리어 → 잠시 뒤 들어오기 전 맵으로 (처음부터 던전이면 데이터의 "clear_to") */
	if (m_Data.Monsters.empty())
		return;

	if (!m_isCleared)
	{
		if (!m_Monsters.empty())
			return;

		m_isCleared = true;
		m_fClearTimer = CLEAR_RETURN_TIME;
		return;
	}

	m_fClearTimer -= fTimeDelta;
	if (m_fClearTimer > 0.f || LEVEL::END != m_eNextLevel)
		return;

	m_eNextLevel = Is_FieldLevel(m_ePrevLevel) && m_ePrevLevel != m_eLevel ? m_ePrevLevel : m_Data.eClearTo;
}

void CLevel_Field::Update_Camera()
{
	/* 로컬 플레이어를 따라간다 (데드존 밖으로 나간 만큼만). 레벨 Update 끝 = 이번 프레임 최종 위치 기준.
	   뷰 행렬만 바꾸면 배치 렌더러가 모든 스프라이트에 적용한다 (UI 그룹이 생기면 UI는 따로 단위 행렬로) */
	if (m_iLocalPlayer < m_Players.size())
		m_Camera.Follow(m_Players[m_iLocalPlayer]->Get_Position().x);

	/* 이번 프레임에 이펙트가 요청한 흔들림 (내려찍기 충격 등) */
	f32_t fStrength = {}, fTime = {};
	for (auto& pMonster : m_Monsters)
	{
		if (pMonster->Pop_CameraShake(fStrength, fTime))
			m_Camera.Shake(fStrength, fTime);
	}
	for (auto& pPlayer : m_Players)
	{
		if (pPlayer->Pop_CameraShake(fStrength, fTime))
			m_Camera.Shake(fStrength, fTime);
	}
	m_Camera.Update_Shake(m_fTimeDelta);

	/* 월드는 보이는 크기(화면 / 배율, 정수)의 렌더 타깃에 1배로 그린 뒤 엔진이 화면으로 확대한다.
	   뷰 = 월드 정수 픽셀로 반올림한 카메라 위치, 투영 = 렌더 타깃 크기 그대로 */
	const f32_t fViewWidth = m_Camera.Get_ViewWidth(), fViewHeight = m_Camera.Get_ViewHeight();
	CGameInstance::Get().Set_PixelScreen(static_cast<uint32_t>(fViewWidth), static_cast<uint32_t>(fViewHeight));

	const float2_t vCamera = m_Camera.Get_SnappedPos();
	CGameInstance::Get().Set_Transform(D3DTS::VIEW, XMMatrixTranslation(-vCamera.x, -vCamera.y, 0.f));
	CGameInstance::Get().Set_Transform(D3DTS::PROJ,
		XMMatrixOrthographicOffCenterLH(0.f, fViewWidth, fViewHeight, 0.f, 0.f, 1.f));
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
