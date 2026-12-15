#include "Level_Field.h"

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
	if (!m_isCleared)
		m_fPlayTime += fTimeDelta;

	__super::Update(fTimeDelta);

	/* 레벨 Update는 오브젝트 Update·Late_Update 뒤에 불린다 → 이번 프레임 위치·애니메이션 프레임 기준으로 판정 */
	Remove_DeadMonsters();
	Sync_RemotePlayers();		/* 원격 플레이어 생성·삭제·위치 적용 (네트워크) */
	Sync_Monsters();			/* 몬스터 방장이 아니면 받은 몬스터 상태 적용 */
	Check_Hits(fTimeDelta);
	Check_Clear(fTimeDelta);
	Update_DungeonSelect();
	Check_DungeonEnter();
	Check_Portals();
	Update_Camera();
	Update_PartyUI();
	Send_LocalState();			/* 이번 프레임 결과(위치·클립)를 보낸다 (초당 20번으로 제한) */
	Send_MonsterState();		/* 몬스터 방장이면 몬스터 상태도 */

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
	/* 디버그: 레벨 시작 후 가장 길었던 프레임 시간 (멈춤 확인용) */
	static f32_t s_fMaxDelta = 0.f, s_fWindow = 0.f, s_fShown = 0.f;
	s_fMaxDelta = max(s_fMaxDelta, m_fTimeDelta);
	if ((s_fWindow += m_fTimeDelta) >= 1.f)		/* 1초마다 새로 잼 */
	{
		s_fShown = s_fMaxDelta;
		s_fMaxDelta = 0.f;
		s_fWindow = 0.f;
	}
	s_fShown = max(s_fShown, s_fMaxDelta);
	string strTitle = string("DNF - ") + Get_LevelName(m_eLevel) + ":" + to_string(CNetSync::Get().Get_Place().iInstance) + " dtmax" + to_string(static_cast<int32_t>(s_fShown * 1000.f)) + "ms";
	if (m_iLocalPlayer < m_Players.size())
	{
		const float3_t vPos = m_Players[m_iLocalPlayer]->Get_Position();
		strTitle += " (" + to_string(static_cast<int32_t>(vPos.x)) + ", " + to_string(static_cast<int32_t>(vPos.y)) + ")";
		strTitle += " cam " + to_string(static_cast<int32_t>(m_Camera.Get_SnappedPos().x));
	}
	if (CNetSync::Get().Is_Online())
		strTitle += " net #" + to_string(CNetSync::Get().Get_MyID()) + " +" + to_string(CNetSync::Get().Get_Members().size());
	if (CNetSync::Get().Is_InParty())
		strTitle += " party" + to_string(CNetSync::Get().Get_PartyID()) + " lead#" + to_string(CNetSync::Get().Get_PartyLeaderID()) + " n" + to_string(CNetSync::Get().Get_PartyMembers().size());
	if (m_iLocalPlayer < m_Players.size())
		strTitle += " me:" + m_Players[m_iLocalPlayer]->Get_Animator()->Get_ClipName() + "#" + to_string(m_Players[m_iLocalPlayer]->Get_Animator()->Get_Frame())
			+ (m_Players[m_iLocalPlayer]->Is_HitStopped() ? " STOP" : "");
	strTitle += m_isMonsterHost ? " HOST" : " PUPPET";
	for (auto& pActor : m_Monsters)		/* 몬스터 (자동 테스트가 두 창을 비교) */
	{
		auto pMonster = static_pointer_cast<CMonster>(pActor);
		strTitle += " m" + to_string(pMonster->Get_NetID()) + "(" + to_string(static_cast<int32_t>(pMonster->Get_Position().x)) + " hp" + to_string(pMonster->Get_HP())
			+ " " + pMonster->Get_Animator()->Get_ClipName() + (pMonster->Is_Frozen() ? " ICE" : "") + (pMonster->Is_Predicting() ? " PRED" : "") + " z" + to_string(static_cast<int32_t>(pMonster->Get_Position().z)) + ")";
	}
	for (auto& pPlayer : m_Players)		/* 원격 캐릭터 위치 (자동 테스트가 상대 창의 내 위치와 비교) */
	{
		if (pPlayer->Is_Local())
			continue;
		const float3_t vPos = pPlayer->Get_Position();
		strTitle += " | #" + to_string(pPlayer->Get_PlayerID()) + " (" + to_string(static_cast<int32_t>(vPos.x)) + ", " + to_string(static_cast<int32_t>(vPos.y)) + ") " + pPlayer->Get_Animator()->Get_ClipName()
			+ " [" + pPlayer->Get_ActionName() + "] fx" + to_string(pPlayer->Get_NumEffects()) + " buff" + to_string(pPlayer->Get_Buffs().size());
	}
	SetWindowTextA(g_hWnd, strTitle.c_str());
#endif

#ifdef USE_IMGUI
	/* 개발 도구 (Level_Field_Debug.cpp). 배포(Release) 빌드에는 없다 */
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
		/* 네트워크 번호 = 표 안 순서. 모든 클라가 같은 레벨 데이터로 만들므로 같은 몬스터는 같은 번호 */
		static_pointer_cast<CMonster>(pGameObject)->Set_NetID(static_cast<uint8_t>(m_Monsters.size()));
		m_Monsters.push_back(static_pointer_cast<CActor>(pGameObject));
	}

	return S_OK;
}

HRESULT CLevel_Field::Ready_Layer_Player(const wstring_t& strLayerTag)
{
	/* 처음에는 로컬(키보드) 플레이어 하나만. 원격 플레이어는 같은 레벨에 있는 파티원이 생기면 Sync_RemotePlayers가 만든다.
	   시작 위치 = 레벨 데이터 "spawns"에서 이전 레벨 이름으로 찾는다 (엘븐가드로 돌아오면 던전 입구 앞) */
	if (!Add_Player(true, 0, m_Data.Get_Spawn(m_ePrevLevel), 1.f))
		return E_FAIL;

	m_iLocalPlayer = 0;
	m_iSelectedPlayer = m_iLocalPlayer;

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

	m_Players.push_back(pPlayer);
	m_PlayerActors.push_back(pPlayer);		/* 몬스터 AI가 노리는 대상 (원격 포함) */
	return pPlayer;
}

void CLevel_Field::Sync_RemotePlayers()
{
	CNetSync& Net = CNetSync::Get();

	/* 1) 나갔거나 다른 장소(레벨·인스턴스)로 간 사람의 캐릭터를 지운다 (Set_Dead → 레이어가 다음 Update 뒤에 뺀다) */
	for (size_t i = m_Players.size(); i-- > 0;)
	{
		const shared_ptr<CPlayer> pPlayer = m_Players[i];
		if (pPlayer->Is_Local())
			continue;

		const CNetSync::MEMBER* pMember = as_const(Net).Find_Member(static_cast<uint16_t>(pPlayer->Get_PlayerID()));
		if (Net.Is_Online() && pMember && Net.Is_SamePlace(*pMember))
			continue;

		pPlayer->Set_Dead();
		m_PlayerActors.erase(remove(m_PlayerActors.begin(), m_PlayerActors.end(), pPlayer), m_PlayerActors.end());
		m_Players.erase(m_Players.begin() + i);
	}

	/* 2) 같은 장소에 있는데 아직 캐릭터가 없는 사람 → 받은 위치에 만든다 */
	if (Net.Is_Online())
	{
		for (const auto& Member : Net.Get_Members())
		{
			if (!Net.Is_SamePlace(Member))
				continue;

			const bool_t isExist = any_of(m_Players.begin(), m_Players.end(), [&Member](const shared_ptr<CPlayer>& pPlayer)
				{ return !pPlayer->Is_Local() && pPlayer->Get_PlayerID() == Member.iID; });
			if (isExist)
				continue;

			CNetSync::REMOTE_POSE Pose;
			if (Net.Sample_Pose(Member.iID, Pose))
				Add_Player(false, Member.iID, Pose.vPos, Pose.fDir);
		}
	}

	/* 3) 원격 캐릭터에 보간한 위치·애니메이션 적용, 그릴 시각이 된 동작 시작 적용, 이펙트 진행 */
	vector<CNetSync::ACTION_EVENT> Actions;
	for (auto& pPlayer : m_Players)
	{
		if (pPlayer->Is_Local())
			continue;

		const uint16_t iID = static_cast<uint16_t>(pPlayer->Get_PlayerID());
		CNetSync::REMOTE_POSE Pose;
		if (Net.Sample_Pose(iID, Pose))
			pPlayer->Apply_NetPose(Pose.vPos, Pose.fDir, Pose.strClip, Pose.fClipTime, Pose.isHittable);

		Actions.clear();
		Net.Pop_DueActions(iID, Actions);
		for (auto& Action : Actions)
			pPlayer->Apply_NetAction(Action.strAction, Action.isCancel);

		pPlayer->Update_Remote(m_fTimeDelta);
	}

	/* 목록이 바뀌었을 수 있으니 로컬·선택 번호를 다시 맞춘다 */
	for (uint32_t i = 0; i < m_Players.size(); ++i)
		if (m_Players[i]->Is_Local())
			m_iLocalPlayer = i;
	if (m_iSelectedPlayer >= m_Players.size())
		m_iSelectedPlayer = m_iLocalPlayer;
}

void CLevel_Field::Sync_Monsters()
{
	CNetSync& Net = CNetSync::Get();

	/* 1) 방장이 바뀌었으면 몬스터를 꼭두각시 ↔ AI로 전환 */
	const bool_t isHost = Net.Is_MonsterHost();
	if (isHost != m_isMonsterHost)
	{
		m_isMonsterHost = isHost;
		for (auto& pActor : m_Monsters)
			static_pointer_cast<CMonster>(pActor)->Set_Puppet(!isHost);
	}
	if (isHost)
		return;

	/* 2) 방장이 보낸 상태를 0.1초 늦은 시점으로 보간해 적용. 아직 못 받았으면 마지막 모습 그대로 */
	if (Net.Sample_Monsters(Net.Get_MonsterHostID(), m_MonsterPoses))
	{
		CEffectTable* pEffects = (m_iLocalPlayer < m_Players.size()) ? &m_Players[m_iLocalPlayer]->Get_EffectTable() : nullptr;

		for (auto& pActor : m_Monsters)
		{
			auto pMonster = static_pointer_cast<CMonster>(pActor);
			auto iter = find_if(m_MonsterPoses.begin(), m_MonsterPoses.end(),
				[&](const CNetSync::MONSTER_POSE& Pose) { return Pose.iID == pMonster->Get_NetID(); });

			/* 방장 목록에 없음 = 방장 화면에서 사라짐. 한 번도 못 본 몬스터(늦게 들어옴)는 파편 없이 조용히 */
			if (iter == m_MonsterPoses.end())
			{
				if (!pMonster->Is_NetSeen())
					pMonster->Set_SkipBurst();
				pMonster->Set_Dead();
				continue;
			}

			pMonster->Apply_NetPose(iter->vPos, iter->fDir, iter->strClip, iter->fClipTime, iter->isHittable);
			if (pMonster->Is_Predicting())
				continue;		/* 예측 중: HP·빙결도 내 예측 값 유지 */

			/* 얼음 이펙트는 때린 사람의 이펙트 표에 있다. 직업이 하나라 내 플레이어의 표에서 같은 이름으로 찾는다 */
			const EFFECT_DESC* pFreeze[3] = {};
			if (iter->fFreeze > 0.f && pEffects && !iter->strFreezeEffect.empty())
			{
				pFreeze[0] = pEffects->Find(iter->strFreezeEffect + "_back");
				pFreeze[1] = pEffects->Find(iter->strFreezeEffect + "_front");
				pFreeze[2] = pEffects->Find(iter->strFreezeEffect + "_break");
			}
			/* 예측이 끝난 직후: 내 얼음은 이미 깨졌는데 방장 쪽은 아직 조금 남아 있다 → 다시 얼지 않게 무시 */
			const f32_t fFreeze = (pMonster->Is_FreezeGrace() && !pMonster->Is_Frozen()) ? 0.f : iter->fFreeze;
			pMonster->Apply_NetStatus(iter->iHP, fFreeze, iter->fBlackout, pFreeze[0], pFreeze[1], pFreeze[2], iter->strFreezeEffect);
		}
	}

	for (auto& pActor : m_Monsters)
		static_pointer_cast<CMonster>(pActor)->Update_Puppet(m_fTimeDelta);
}

void CLevel_Field::Send_MonsterState()
{
	CNetSync& Net = CNetSync::Get();
	if (!m_isMonsterHost || !Net.Is_Online())
		return;

	vector<NET_MONSTER> Monsters;
	for (auto& pActor : m_Monsters)
	{
		if (pActor->Is_Dead() || Monsters.size() >= MAX_NET_MONSTERS)
			continue;
		auto pMonster = static_pointer_cast<CMonster>(pActor);
		const float3_t vPos = pMonster->Get_Position();
		const shared_ptr<CAnimator> pAnimator = pMonster->Get_Animator();

		NET_MONSTER M;
		M.iID = pMonster->Get_NetID();
		M.iDir = pMonster->Get_Dir() < 0.f ? -1 : 1;
		M.iFlags = pMonster->Is_Hittable() ? MONSTER_FLAG_HITTABLE : 0;
		M.fX = vPos.x;
		M.fY = vPos.y;
		M.fZ = vPos.z;
		M.fClipTime = pAnimator->Get_ClipTime();
		M.iHP = pMonster->Get_HP();
		M.fFreeze = pMonster->Get_FreezeTime();
		M.fBlackout = pMonster->Get_BlackoutTime();
		Copy_Name(M.szClip, sizeof(M.szClip), pAnimator->Get_ClipName().c_str());
		Copy_Name(M.szFreezeEffect, sizeof(M.szFreezeEffect), pMonster->Get_FreezeEffect().c_str());
		Monsters.push_back(M);
	}
	Net.Send_MonsterState(Monsters);
}

void CLevel_Field::Add_NetHitEvents(vector<CActor::HIT_EVENT>& Events)
{
	vector<CNetSync::NET_HIT> Hits;
	CNetSync::Get().Pop_Hits(Hits);
	if (!m_isMonsterHost)
		return;		/* 방장이 아니면 버린다 (방장이 바뀌는 순간 잠깐 겹칠 수 있음) */

	for (auto& Hit : Hits)
	{
		/* 때린 사람 = 그 번호의 원격 플레이어. hit 데이터는 그 사람의 동작 표(같은 직업 데이터)에서 찾는다 */
		auto iterPlayer = find_if(m_Players.begin(), m_Players.end(), [&](const shared_ptr<CPlayer>& p)
			{ return !p->Is_Local() && p->Get_PlayerID() == Hit.iSenderID; });
		shared_ptr<CMonster> pMonster = Find_NetMonster(Hit.iMonsterID);
		if (iterPlayer == m_Players.end() || !pMonster || !pMonster->Is_Hittable())
			continue;

		const ACTION_DESC* pDesc = (*iterPlayer)->Find_Action(Hit.strAction);
		if (!pDesc || Hit.iHit >= pDesc->Hits.size())
			continue;

		const HIT_DESC& Desc = pDesc->Hits[Hit.iHit];
		Events.push_back(CActor::HIT_EVENT{ iterPlayer->get(), pMonster.get(), Hit.strAction, Hit.iHit, 0,
			Desc.fStun, Desc.fHitStop, Desc.fPush, Desc.fLaunch, Desc.iDamage, Hit.fDir, Hit.isProjectile, &Desc });
	}
}

shared_ptr<CMonster> CLevel_Field::Find_NetMonster(uint8_t iID) const
{
	for (auto& pActor : m_Monsters)
	{
		auto pMonster = static_pointer_cast<CMonster>(pActor);
		if (pMonster->Get_NetID() == iID && !pMonster->Is_Dead())
			return pMonster;
	}
	return nullptr;
}

void CLevel_Field::Send_LocalState()
{
	if (m_iLocalPlayer >= m_Players.size())
		return;

	const shared_ptr<CPlayer>& pPlayer = m_Players[m_iLocalPlayer];

	/* 이번 프레임에 시작한 동작: 바로 보낸다 (STATE보다 먼저 → 받는 쪽에서 같은 시각이면 동작이 먼저 걸림) */
	vector<CPlayer::STARTED_ACTION> Started;
	pPlayer->Pop_StartedActions(Started);
	for (auto& Action : Started)
		CNetSync::Get().Send_Action(Action.strName, Action.isCancel);

	const shared_ptr<CAnimator> pAnimator = pPlayer->Get_Animator();
	CNetSync::Get().Send_LocalState(pPlayer->Get_Position(), pPlayer->Get_Dir(),
		pAnimator->Get_ClipName(), pAnimator->Get_ClipTime(), pPlayer->Is_Hittable(), pPlayer->Get_HP(), pPlayer->Get_MaxHP());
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
			if (!pMonster->Get_DeathPieces().empty() && !pMonster->Is_SkipBurst())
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

	/* 원격 플레이어의 공격도 판정은 돌리되 결과는 버린다 (데미지는 그 플레이어의 클라가 적용).
	   돌리는 이유 = 투사체 모양: 귀문반 구체가 몬스터에 닿으면 느려지고, 수명이 끝나면 폭발 투사체가 이어 나오는 처리가 판정 안에 있다 */
	vector<CActor::HIT_EVENT> RemoteEvents;
	for (auto& pPlayer : m_Players)
		if (!pPlayer->Is_Local())
			pPlayer->Check_Hits(m_Monsters, RemoteEvents);

	/* 몬스터 방장: 다른 사람이 보낸 HIT도 내 판정 결과처럼 적용 (때린 사람 화면 기준 판정이므로 위치를 다시 검사하지 않음) */
	const size_t iNumLocalEvents = Events.size();
	Add_NetHitEvents(Events);

	/* 피격 이펙트: 내 화면에서 판정한 것만 (내 공격·나를 때린 몬스터 + 원격 플레이어 공격은 모양만).
	   다른 사람이 보낸 HIT(방장만 받음)는 같은 타격을 원격 판정으로 이미 띄웠으므로 빼서 두 번 뜨지 않게 */
	if (m_pHitEffect)
	{
		static const vector<string> NO_FX;
		for (auto* pList : { &Events, &RemoteEvents })
		{
			const size_t iCount = (pList == &Events) ? iNumLocalEvents : pList->size();
			for (size_t i = 0; i < iCount; ++i)
			{
				const CActor::HIT_EVENT& Event = (*pList)[i];
				m_pHitEffect->Add(Event.pTarget->Get_HurtBox(), Event.fDir, Event.pHit ? Event.pHit->HitFx : NO_FX);
			}
		}
	}

	for (size_t iEvent = 0; iEvent < Events.size(); ++iEvent)
	{
		const CActor::HIT_EVENT& Event = Events[iEvent];
		const bool_t isNetHit = (iEvent >= iNumLocalEvents);		/* 다른 사람이 때린 것 (방장만) */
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
				tReaction.strFreezeEffect = Event.pHit->strFreezeEffect;
			}
		}

		/* 데미지 숫자: 맞은 쪽 피격 박스 위 (반응으로 박스가 낮아지기 전 위치) */
		if (m_pDamageFont)
		{
			const BOX3 tHurt = Event.pTarget->Get_HurtBox();
			const float3_t vHead((tHurt.vMin.x + tHurt.vMax.x) * 0.5f, Event.pTarget->Get_Position().y, tHurt.vMax.z + 10.f);
			m_pDamageFont->Add(vHead, tReaction.iDamage, isPlayerHit ? CDamageFont::STYLE::PLAYER : CDamageFont::STYLE::MONSTER, Event.pTarget);
		}

		/* 결과창 기록: 내가 준 데미지·히트, 내가 받은 데미지 */
		const CActor* pLocal = m_iLocalPlayer < m_Players.size() ? m_Players[m_iLocalPlayer].get() : nullptr;
		if (!isPlayerHit && !isNetHit && Event.pAttacker == pLocal)
		{
			m_iDealtDamage += static_cast<uint32_t>(max(0, tReaction.iDamage));
			++m_iDealtHits;
		}
		if (isPlayerHit && Event.pTarget == pLocal)
			m_iTakenDamage += static_cast<uint32_t>(max(0, tReaction.iDamage));

		/* 몬스터 HP 막대: 내가 때린 몬스터 */
		if (!isPlayerHit && !isNetHit && m_pMonsterHud && Event.pAttacker == pLocal)
		{
			auto iter = find_if(m_Monsters.begin(), m_Monsters.end(), [&](const shared_ptr<CActor>& p) { return p.get() == Event.pTarget; });
			if (m_Monsters.end() != iter)
				m_pMonsterHud->Set_Target(static_pointer_cast<CMonster>(*iter));
		}

		/* 방장이 아닌데 내가 몬스터를 때렸다: 몬스터 HP·반응의 최종 결과는 방장이 정하므로 방장에게 알린다.
		   동시에 내 화면에서는 반응을 예측해 바로 보여 준다 (방장 결과는 왕복 + 0.1초 뒤에 오므로 기다리면 늦게 느껴짐).
		   막타는 예측하지 않는다: 내 화면에서 먼저 죽였는데 방장 쪽에서 안 죽으면(기상 무적 등) 되살릴 수 없으므로 → 쓰러지는 연출은 방장 결과로 */
		if (!isPlayerHit && !m_isMonsterHost)
		{
			auto pMonster = static_pointer_cast<CMonster>(*find_if(m_Monsters.begin(), m_Monsters.end(),
				[&](const shared_ptr<CActor>& p) { return p.get() == Event.pTarget; }));
			CNetSync::Get().Send_Hit(pMonster->Get_NetID(), static_cast<uint8_t>(Event.iHit),
				Event.isProjectile, Event.fDir, Event.strAction);

			HIT_REACTION tPredict = tReaction;
			tPredict.iDamage = min(tPredict.iDamage, max(0, pMonster->Get_HP() - 1));
			pMonster->Predict_Hit(tPredict);
		}
		else
			Event.pTarget->Take_Hit(tReaction);

		if (!Event.isProjectile && !isNetHit)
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
	if (m_iLocalPlayer < m_Players.size())
		m_Players[m_iLocalPlayer]->Set_InputBlocked(false);
}

void CLevel_Field::Update_PartyUI()
{
	if (m_pHud)
		m_pHud->Set_Player(m_iLocalPlayer < m_Players.size() ? m_Players[m_iLocalPlayer] : nullptr);
	if (!m_pPartyUI)
		return;

	CNetSync& Net = CNetSync::Get();
	const float2_t vCam = m_Camera.Get_SnappedPos();		/* UI 픽셀 = 월드 - 카메라 (1배 렌더 타깃) */

	vector<CPartyUI::PICK_TARGET> Targets;
	vector<CPartyUI::NAME_TAG> NameTags;
	for (auto& pPlayer : m_Players)
	{
		const float3_t vPos = pPlayer->Get_Position();
		const uint16_t iID = static_cast<uint16_t>(pPlayer->Get_PlayerID());

		/* 이름표: 나 = 흰색, 파티원 = 연두, 그 밖 = 회색 (이름이 없으면 오프라인 나 → 안 그림) */
		CPartyUI::NAME_TAG Tag;
		Tag.strName = pPlayer->Is_Local() ? Net.Get_MyName() : Net.Get_Name(iID);
		if (pPlayer->Is_Local() && Tag.strName.empty() && Net.Is_Online())
			Tag.strName = Net.Get_Name(Net.Get_MyID());
		/* 머리 위: 화면 y = 발밑 y - 피격 박스 윗면 높이(점프하면 같이 올라감) - 글자 높이 - 여백 */
		const BOX3 HeadBox = pPlayer->Get_HurtBox();
		Tag.vPos = float2_t(vPos.x, vPos.y - HeadBox.vMax.z - 20.f);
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
		if (m_iLocalPlayer < m_Players.size())
			m_Players[m_iLocalPlayer]->Set_InputBlocked(false);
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
		if (!m_Monsters.empty())
			return;

		m_isCleared = true;
		m_fClearTimer = CLEAR_RETURN_TIME;

		/* 결과창: 내 기록을 파티원에게 보내고 창을 연다. 캐릭터는 그 자리에 멈춤 */
		CNetSync::DUNGEON_RESULT Mine;
		Mine.iID = CNetSync::Get().Get_MyID();
		Mine.fTime = m_fPlayTime;
		Mine.iDamage = m_iDealtDamage;
		Mine.iHits = m_iDealtHits;
		Mine.iTaken = m_iTakenDamage;
		CNetSync::Get().Send_DungeonResult(Mine);
		if (m_pResult)
			m_pResult->Open(Mine, CLEAR_RETURN_TIME);
		if (m_iLocalPlayer < m_Players.size())
			m_Players[m_iLocalPlayer]->Set_InputBlocked(true);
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
