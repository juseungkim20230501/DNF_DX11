#include "Monster.h"

#include "GameInstance.h"

#include <fstream>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

CMonster::CMonster(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CActor { pDevice, pContext }
{
}

CMonster::~CMonster()
{
}

HRESULT CMonster::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CMonster::Initialize(void* pArg)
{
	/* 종류 이름은 컴포넌트를 붙이기 전에 알아야 한다 */
	if (nullptr == pArg)
		return E_FAIL;
	const MONSTER_DESC* pDesc = static_cast<MONSTER_DESC*>(pArg);
	m_strName = pDesc->strName;

	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (FAILED(Ready_Components(pDesc->iLevel)))
		return E_FAIL;

	if (FAILED(Load_Data()))
		return E_FAIL;

	/* 몬스터마다 다른 난수열 (같은 시드면 모두 똑같이 움직인다) */
	m_Random.seed(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this) >> 4));
	Set_MaxHP(m_tData.iHP);
	Change_State(STATE::IDLE);

	return S_OK;
}

HRESULT CMonster::Load_Data()
{
	const string strDir = "../Resources/Data/";
	ifstream File(strDir + m_strName + ".json");
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return E_FAIL;

	auto ReadPair = [&](const char* pKey, f32_t (&Out)[2]) {
		if (Json.contains(pKey) && Json[pKey].is_array() && 2 == Json[pKey].size())
		{
			Out[0] = Json[pKey][0];
			Out[1] = Json[pKey][1];
		}
	};
	ReadPair("speed", m_tData.fSpeed);
	ReadPair("think", m_tData.fThink);
	ReadPair("walk_time", m_tData.fWalkTime);
	ReadPair("attack_range", m_tData.fAttackRange);
	ReadPair("attack_cooldown", m_tData.fAttackCooldown);
	m_tData.fSight = Json.value("sight", m_tData.fSight);
	m_tData.iHP = Json.value("hp", m_tData.iHP);
	m_tData.strDisplayName = Json.value("display_name", m_strName);
	m_tData.iHPLines = max(1u, Json.value("hp_lines", m_tData.iHPLines));
	m_tData.isBoss = Json.value("boss", m_tData.isBoss);
	const string strPieces = Json.value("death_pieces", string());
	m_tData.strDeathPieces = wstring_t(strPieces.begin(), strPieces.end());
	m_tData.iDeathPieceCount = Json.value("death_piece_count", m_tData.iDeathPieceCount);
	m_tData.isSuperArmor = Json.value("superarmor", m_tData.isSuperArmor);
	m_isSuperArmor = m_tData.isSuperArmor;
	ReadPair("wander_range", m_tData.fWanderRange);
	ReadPair("engage_range", m_tData.fEngageRange);
	m_tData.fWanderChance = Json.value("wander_chance", m_tData.fWanderChance);
	m_tData.fWanderSpeed = Json.value("wander_speed", m_tData.fWanderSpeed);
	m_tData.fApproachJitter = Json.value("approach_jitter", m_tData.fApproachJitter);
	for (auto& Item : Json.value("attacks", nlohmann::json::array()))
	{
		MONSTER_DATA::MONSTER_ATTACK Attack{};
		if (Item.is_string())
		{
			Attack.strName = Item.get<string>();
			Attack.fMaxX = m_tData.fAttackRange[0];
			Attack.fDepth = m_tData.fAttackRange[1];
		}
		else
		{
			Attack.strName = Item.value("name", string());
			if (Item.contains("range") && 2 == Item["range"].size())
			{
				Attack.fMinX = Item["range"][0];
				Attack.fMaxX = Item["range"][1];
			}
			Attack.fDepth = Item.value("depth", m_tData.fAttackRange[1]);
			Attack.isMelee = false;
		}
		m_tData.Attacks.push_back(Attack);
	}
	if (Json.contains("hurtbox") && 4 == Json["hurtbox"].size())
		m_tHurtBox = { Json["hurtbox"][0], Json["hurtbox"][1], Json["hurtbox"][2], Json["hurtbox"][3] };

	const string strActions = strDir + m_strName + "_actions.json";
	if (FAILED(m_Actions.Load(wstring_t(strActions.begin(), strActions.end()).c_str())))
		return E_FAIL;

	Load_Effects(m_strName);

	return S_OK;
}

void CMonster::Update(f32_t fTimeDelta)
{
	/* 꼭두각시: 레벨이 받은 상태를 넣고 Update_Puppet을 부른다. 여기서는 아무것도 계산하지 않는다 */
	if (m_isPuppet)
		return;

	/* 히트스톱 중에는 애니메이션·경직·공중 이동 모두 멈춘다 */
	if (Update_HitStop(fTimeDelta))
		return;

	m_fCooldown = max(0.f, m_fCooldown - fTimeDelta);
	m_Effects.Update(fTimeDelta);		/* 이미 생긴 이펙트는 맞아서 동작이 끊겨도 끝까지 재생 */

	/* 피격 반응 중에는 AI 정지 */
	if (Update_HitReaction(fTimeDelta))
	{
		m_pAnimatorCom->Update(fTimeDelta);

		/* 죽음: 누운 채로 점점 투명해지다가 사라진다 (레이어가 이번 Update 뒤에 목록에서 뺀다) */
		if (m_fDeathFade > 0.f)
		{
			m_fDeathFade -= fTimeDelta;
			m_fAlpha = max(0.f, m_fDeathFade / DEATH_FADE_TIME);
			if (m_fDeathFade <= 0.f)
				Set_Dead();
		}
		return;
	}

	switch (m_eState)
	{
	case STATE::IDLE:
		m_fThinkTime -= fTimeDelta;
		if (m_fThinkTime <= 0.f && s_isAIEnabled)
			Think();
		break;

	case STATE::WALK:
		Update_Walk(fTimeDelta);
		break;

	case STATE::WANDER:
		Update_Wander(fTimeDelta);
		break;

	case STATE::ATTACK:
		Update_Attack(fTimeDelta);
		break;

	default:
		break;
	}

	m_pAnimatorCom->Update(fTimeDelta);
	Spawn_ActionEffects();
}

string CMonster::Read_DeathPieces(const string& strName)
{
	ifstream File("../Resources/Data/" + strName + ".json");
	if (!File.is_open())
		return string();

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return string();

	return Json.value("death_pieces", string());
}

/* ───────── AI ───────── */

f32_t CMonster::Random(const f32_t (&Range)[2])
{
	return uniform_real_distribution<f32_t>(Range[0], max(Range[0], Range[1]))(m_Random);
}

shared_ptr<CActor> CMonster::Find_Target() const
{
	if (nullptr == m_pTargets)
		return nullptr;

	/* 시야 안에서 가장 가까운 플레이어. 기상 무적 등 못 맞히는 대상은 제외 */
	const float3_t vPosition = Get_Position();
	shared_ptr<CActor> pBest = { nullptr };
	f32_t fBest = m_tData.fSight;
	for (auto& pTarget : *m_pTargets)
	{
		if (!pTarget || !pTarget->Is_Hittable())
			continue;
		const float3_t vTarget = pTarget->Get_Position();
		const f32_t fDist = hypotf(vTarget.x - vPosition.x, vTarget.y - vPosition.y);
		if (fDist < fBest)
		{
			fBest = fDist;
			pBest = pTarget;
		}
	}
	return pBest;
}

shared_ptr<CActor> CMonster::Get_Target() const
{
	shared_ptr<CActor> pTarget = m_pTarget.lock();
	if (!pTarget || !pTarget->Is_Hittable())
		return nullptr;
	const float3_t vPosition = Get_Position();
	const float3_t vTarget = pTarget->Get_Position();
	return hypotf(vTarget.x - vPosition.x, vTarget.y - vPosition.y) < m_tData.fSight ? pTarget : nullptr;
}

shared_ptr<CActor> CMonster::Select_Target()
{
	shared_ptr<CActor> pNearest = Find_Target();
	shared_ptr<CActor> pCurrent = Get_Target();

	/* 지금 대상이 유효하면, 가장 가까운 대상이 그보다 MARGIN 이상 가까울 때만 바꾼다 (거리가 비슷하면 왔다 갔다 하지 않게) */
	if (pCurrent && pNearest && pNearest != pCurrent)
	{
		const float3_t vPosition = Get_Position();
		auto Dist = [&](const CActor& Target) {
			const float3_t vTarget = Target.Get_Position();
			return hypotf(vTarget.x - vPosition.x, vTarget.y - vPosition.y);
		};
		if (Dist(*pNearest) + TARGET_SWITCH_MARGIN > Dist(*pCurrent))
			pNearest = pCurrent;
	}

	m_pTarget = pNearest;
	return pNearest;
}

bool_t CMonster::Is_InAttackRange(const CActor& Target) const
{
	const float3_t vPosition = Get_Position();
	const float3_t vTarget = Target.Get_Position();
	return fabsf(vTarget.x - vPosition.x) <= m_tData.fAttackRange[0]
		&& fabsf(vTarget.y - vPosition.y) <= m_tData.fAttackRange[1];
}

bool_t CMonster::Is_InAttackRange(const CActor& Target, const MONSTER_DATA::MONSTER_ATTACK& Attack) const
{
	const float3_t vPosition = Get_Position();
	const float3_t vTarget = Target.Get_Position();
	const f32_t fDx = fabsf(vTarget.x - vPosition.x);
	return fDx >= Attack.fMinX && fDx <= Attack.fMaxX && fabsf(vTarget.y - vPosition.y) <= Attack.fDepth;
}

void CMonster::Face(const CActor& Target)
{
	const f32_t fDx = Target.Get_Position().x - Get_Position().x;
	if (fabsf(fDx) > 1.f)
		m_fDir = fDx > 0.f ? 1.f : -1.f;
}

bool_t CMonster::Chance(f32_t fProbability)
{
	return uniform_real_distribution<f32_t>(0.f, 1.f)(m_Random) < fProbability;
}

void CMonster::Think()
{
	const shared_ptr<CActor> pTarget = Select_Target();
	if (nullptr == pTarget)
	{
		/* 시야에 아무도 없을 때만 가끔 주변을 어슬렁거린다 (대상이 보이면 바로 다가간다) */
		if (Chance(m_tData.fWanderChance))
			Start_Wander();
		else
			m_fThinkTime = Random(m_tData.fThink);
		return;
	}

	Face(*pTarget);

	/* 근접 사거리 (여기 들어오면 다가가기를 멈춘다) */
	const bool_t isInRange = Is_InAttackRange(*pTarget);

	/* 쿨타임 끝 → 지금 거리에서 쓸 수 있는 공격 중 하나 (근접은 근접 사거리, 돌진 등은 그 공격의 거리 범위) */
	if (m_fCooldown <= 0.f)
	{
		vector<const MONSTER_DATA::MONSTER_ATTACK*> Usable;
		for (auto& Attack : m_tData.Attacks)
		{
			if (Is_InAttackRange(*pTarget, Attack))
				Usable.push_back(&Attack);
		}

		if (!Usable.empty())
		{
			const MONSTER_DATA::MONSTER_ATTACK* pPick = Usable[uniform_int_distribution<size_t>(0, Usable.size() - 1)(m_Random)];
			const ACTION_DESC* pAction = m_Actions.Find(pPick->strName);
			if (nullptr != pAction)
			{
				Set_Action(pPick->strName, pAction);
				Change_State(STATE::ATTACK);
				return;
			}
		}
	}

	/* 근접 사거리 안이면 그 자리에서 잠깐 더 대기 */
	if (isInRange)
	{
		m_fThinkTime = Random(m_tData.fThink) * 0.5f;
		return;
	}

	Change_State(STATE::WALK);
}

void CMonster::Update_Walk(f32_t fTimeDelta)
{
	const shared_ptr<CActor> pTarget = s_isAIEnabled ? Get_Target() : nullptr;	/* 걷는 동안 대상 고정 */
	if (nullptr == pTarget)
	{
		Change_State(STATE::IDLE);
		m_fThinkTime = 0.f;		/* 대상이 사라짐(죽음·기상 무적·시야 밖) → 바로 다시 고른다 */
		return;
	}

	Face(*pTarget);

	/* 목표 지점: 대상의 정면 쪽, 이번에 뽑은 거리(사거리 × engage_range 랜덤) 지점.
	   사거리 경계에 닿자마자 멈추지 않고 거기까지 붙는다 → 몬스터마다 서는 거리가 달라 덜 겹쳐 보인다.
	   깊이(y)는 멀리 있을 때 대상 줄에서 비껴 걷다가 가까워지면(x 거리가 사거리 2배 안) 대상 줄로 맞춘다 → 직선이 아니라 휘어서 다가온다 */
	const float3_t vTarget = pTarget->Get_Position();
	float3_t vPosition = Get_Position();
	const f32_t fSide = vPosition.x < vTarget.x ? -1.f : 1.f;
	const f32_t fGoalX = vTarget.x + fSide * m_fEngageDistance;
	const bool_t isFar = fabsf(fGoalX - vPosition.x) > m_tData.fAttackRange[0] * 2.f;
	const f32_t fGoalY = vTarget.y + (isFar ? m_fApproachOffsetY : 0.f);

	auto Approach = [](f32_t fFrom, f32_t fTo, f32_t fStep) {
		return fabsf(fTo - fFrom) <= fStep ? fTo : fFrom + copysignf(fStep, fTo - fFrom);
	};
	vPosition.x = clamp(Approach(vPosition.x, fGoalX, m_tData.fSpeed[0] * fTimeDelta), g_fFloorLeft, g_fFloorRight);
	vPosition.y = clamp(Approach(vPosition.y, fGoalY, m_tData.fSpeed[1] * fTimeDelta), g_fFloorTop, g_fFloorBottom);
	Set_Position(vPosition);

	/* 목표 지점 도착 = 사거리 안 → 바로 다시 생각 (공격 또는 대기). 벽에 막혀 못 가면 걷는 시간이 끝날 때 생각 */
	if (vPosition.x == fGoalX && vPosition.y == fGoalY)
	{
		Change_State(STATE::IDLE);
		m_fThinkTime = 0.f;
		return;
	}

	m_fWalkTime -= fTimeDelta;
	if (m_fWalkTime <= 0.f)
		Change_State(STATE::IDLE);
}

void CMonster::Start_Wander()
{
	/* 지금 위치 주변 아무 지점 (바닥 범위 안) */
	const float3_t vPosition = Get_Position();
	const f32_t fRangeX[2] = { -m_tData.fWanderRange[0], m_tData.fWanderRange[0] };
	const f32_t fRangeY[2] = { -m_tData.fWanderRange[1], m_tData.fWanderRange[1] };
	m_vWanderGoal.x = clamp(vPosition.x + Random(fRangeX), g_fFloorLeft, g_fFloorRight);
	m_vWanderGoal.y = clamp(vPosition.y + Random(fRangeY), g_fFloorTop, g_fFloorBottom);

	Change_State(STATE::WANDER);
}

void CMonster::Update_Wander(f32_t fTimeDelta)
{
	/* 어슬렁거리다 대상이 시야에 들어오면 바로 다시 생각 (다가간다) */
	if (s_isAIEnabled && nullptr != Find_Target())
	{
		Change_State(STATE::IDLE);
		m_fThinkTime = 0.f;
		return;
	}

	float3_t vPosition = Get_Position();
	const f32_t fDx = m_vWanderGoal.x - vPosition.x;
	const f32_t fDy = m_vWanderGoal.y - vPosition.y;

	/* 가는 방향을 본다 (뒷걸음질로 보이지 않게) */
	if (fabsf(fDx) > 1.f)
		m_fDir = fDx > 0.f ? 1.f : -1.f;

	const f32_t fStepX = m_tData.fSpeed[0] * m_tData.fWanderSpeed * fTimeDelta;
	const f32_t fStepY = m_tData.fSpeed[1] * m_tData.fWanderSpeed * fTimeDelta;
	vPosition.x += fabsf(fDx) <= fStepX ? fDx : copysignf(fStepX, fDx);
	vPosition.y += fabsf(fDy) <= fStepY ? fDy : copysignf(fStepY, fDy);
	Set_Position(vPosition);

	/* 도착하거나 시간이 다 되면 다시 생각 */
	m_fWalkTime -= fTimeDelta;
	if ((fabsf(fDx) <= fStepX && fabsf(fDy) <= fStepY) || m_fWalkTime <= 0.f)
		Change_State(STATE::IDLE);
}

void CMonster::Update_Attack(f32_t fTimeDelta)
{
	/* 동작 이동 (바라보는 방향으로 move px/s) */
	if (0.f != m_pAction->fMoveSpeed)
	{
		float3_t vPosition = Get_Position();
		vPosition.x = clamp(vPosition.x + m_pAction->fMoveSpeed * m_fDir * fTimeDelta, g_fFloorLeft, g_fFloorRight);
		Set_Position(vPosition);
	}

	if (m_pAnimatorCom->Is_Finished())
	{
		Clear_Action();
		m_fCooldown = Random(m_tData.fAttackCooldown);
		Change_State(STATE::IDLE);
	}
}

/* ───────── 상태 ───────── */

void CMonster::Set_Puppet(bool_t isPuppet)
{
	if (m_isPuppet == isPuppet)
		return;
	m_isPuppet = isPuppet;

	/* 어느 쪽으로 바뀌든 진행 중이던 동작·피격 반응은 버린다 (상태의 주인이 바뀜) */
	Clear_Action();
	m_HitReaction.Reset();
	m_fHitStop = 0.f;
	m_isPredicting = m_isBlendPending = false;
	m_fBlendTime = m_fFreezeGrace = 0.f;

	if (!isPuppet)
	{
		/* 방장이 나가서 내가 이어받음: 받은 마지막 위치·HP에서 AI를 다시 시작 */
		if (!Is_Alive())
		{
			Set_Dead();			/* 쓰러지는 중이던 몬스터 → 바로 사라짐(파편) */
			return;
		}
		float3_t vPos = Get_Position();
		vPos.z = 0.f;
		Set_Position(vPos);
		Change_State(STATE::IDLE);
	}
}

void CMonster::Apply_NetPose(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable)
{
	m_strNetClip = strClip;
	m_isNetSeen = true;
	if (m_isPredicting)
		return;		/* 예측 중: 내 반응이 우선 (방장 결과는 아직 과거 모습이라 따르면 반응이 되감겨 보임) */

	/* 예측이 막 끝남: 예측 위치와 방장 위치의 차이를 0.2초 동안 줄여 간다 (순간이동 대신 미끄러지듯 맞춤) */
	if (m_isBlendPending)
	{
		XMStoreFloat3(&m_vBlendOffset, XMLoadFloat3(&m_vBlendFrom) - XMLoadFloat3(&vPos));
		m_fBlendTime = PREDICT_BLEND_TIME;
		m_isBlendPending = false;
	}
	float3_t vShown = vPos;
	if (m_fBlendTime > 0.f)
		XMStoreFloat3(&vShown, XMLoadFloat3(&vPos) + XMLoadFloat3(&m_vBlendOffset) * (m_fBlendTime / PREDICT_BLEND_TIME));

	Set_Position(vShown);
	m_fDir = fDir;
	if (m_pAnimatorCom->Find_Clip(strClip))
	{
		m_pAnimatorCom->Play(strClip);
		m_pAnimatorCom->Seek(fClipTime);
	}
	m_isNetHittable = isHittable;
}

bool_t CMonster::Is_ReactionClip(const string& strClip)
{
	return strClip == "hit1" || strClip == "hit2" || strClip == "air" || strClip == "bounce" || strClip == "down" || strClip == "getup";
}

void CMonster::Predict_Hit(const HIT_REACTION& tReaction)
{
	if (!m_isPuppet)
		return;

	const bool_t wasPredicting = m_isPredicting;
	m_isPredicting = true;
	m_isBlendPending = false;
	m_fBlendTime = 0.f;
	Take_Hit(tReaction);

	/* 반응이 안 생겼으면(슈퍼아머, 빙결 없음) 예측할 것이 없다 → 방장 상태를 계속 따른다 (공격 모션이 멈추지 않게) */
	if (!m_HitReaction.Is_Active() && !Is_Frozen())
	{
		m_isPredicting = wasPredicting;
		return;
	}
	m_fPredictTime = 0.f;
	m_fPredictWait = 0.f;
}

void CMonster::Update_Puppet(f32_t fTimeDelta)
{
	if (!m_isPuppet)
		return;

	m_fFreezeGrace = max(0.f, m_fFreezeGrace - fTimeDelta);

	/* 예측 중: 원래 몬스터 Update처럼 히트스톱·빙결 → 피격 반응을 내 화면에서 직접 돌린다 */
	if (m_isPredicting)
	{
		m_fPredictTime += fTimeDelta;
		if (!Update_HitStop(fTimeDelta))
		{
			m_Effects.Update(fTimeDelta);
			Update_HitReaction(fTimeDelta);
			m_pAnimatorCom->Update(fTimeDelta);
		}

		/* 끝내기: 내 반응이 끝났고, 방장 결과가 도착할 만큼 시간이 지났고, 방장 쪽도 반응 클립이 끝났으면.
		   방장 쪽이 아직 반응 중인데 돌아가면 끝난 반응이 다시 한 번 재생돼 보인다 → 최대 0.6초까지 기다림 */
		const bool_t isLocalDone = !m_HitReaction.Is_Active() && !Is_Frozen() && m_fHitStop <= 0.f;
		if (isLocalDone && m_fPredictTime >= PREDICT_MIN_TIME)
		{
			m_fPredictWait += fTimeDelta;
			if (!Is_ReactionClip(m_strNetClip) || m_fPredictWait > PREDICT_MAX_WAIT)
			{
				m_isPredicting = false;
				m_isBlendPending = true;
				m_vBlendFrom = Get_Position();
				m_fFreezeGrace = 0.5f;
			}
		}
		return;
	}

	m_fBlendTime = max(0.f, m_fBlendTime - fTimeDelta);
	m_Effects.Update(fTimeDelta);

	/* 공격 동작은 보내지 않고 클립으로 알아낸다: 지금 클립이 공격 동작의 클립이면 그 동작.
	   동작이 걸려야 ① 동작 이펙트(타우 캡틴 내려찍기 충격파)가 나오고 ② 내 플레이어가 그 공격에 맞는 판정을 할 수 있다 */
	const string& strClip = m_pAnimatorCom->Get_ClipName();
	if (m_pAction && m_pAction->strClip != strClip)
		Clear_Action();

	if (!m_pAction)
	{
		for (auto& Attack : m_tData.Attacks)
		{
			const ACTION_DESC* pDesc = m_Actions.Find(Attack.strName);
			if (pDesc && pDesc->strClip == strClip)
			{
				Set_Action(Attack.strName, pDesc);
				break;
			}
		}
	}

	if (m_pAction)
		Spawn_ActionEffects();
}

void CMonster::Change_State(STATE eState)
{
	m_eState = eState;

	switch (eState)
	{
	case STATE::IDLE:
		m_fThinkTime = Random(m_tData.fThink);		/* 맞고 일어난 직후에도 바로 반격하지 않는다 */
		m_pAnimatorCom->Play("idle");
		break;

	case STATE::WALK:
	{
		m_fWalkTime = Random(m_tData.fWalkTime);
		const f32_t fJitter[2] = { -m_tData.fApproachJitter, m_tData.fApproachJitter };
		m_fApproachOffsetY = Random(fJitter);
		m_fEngageDistance = m_tData.fAttackRange[0] * Random(m_tData.fEngageRange);
		m_pAnimatorCom->Play("walk");
		break;
	}

	case STATE::WANDER:
		m_fWalkTime = Random(m_tData.fWalkTime);
		m_pAnimatorCom->Play("walk");
		break;

	case STATE::ATTACK:
		m_pAnimatorCom->Play(m_pAction->strClip, true);
		break;

	default:
		break;
	}
}

void CMonster::On_HitReactionStart()
{
	/* 공격은 CActor가 이미 끊었다. AI 상태만 대기로 (반응이 끝날 때까지 쓰이지 않음) */
	m_eState = STATE::IDLE;
}

void CMonster::On_Death()
{
	/* 파편이 있으면 바로 지운다 → 레벨이 지우면서 그 자리에 파편을 터뜨린다. 없으면 누운 채 서서히 사라진다 */
	if (!m_tData.strDeathPieces.empty())
		Set_Dead();
	else
		m_fDeathFade = DEATH_FADE_TIME;
}

void CMonster::On_HitReactionEnd()
{
	Change_State(STATE::IDLE);
	m_pAnimatorCom->Play("idle", true);
}

HRESULT CMonster::Ready_Components(uint32_t iLevel)
{
	/* 프로토타입 이름 규칙은 CLoader와 같다: *_Monster_<이름> (몸과 무기는 한 장으로 구워 둠) */
	const wstring_t strName(m_strName.begin(), m_strName.end());
	if (FAILED(__super::Add_SpriteLayer(iLevel, TEXT("Prototype_Component_SpriteSheet_Monster_") + strName, TEXT("Com_Sprite_Body"))))
		return E_FAIL;

	if (FAILED(__super::Add_Animator(iLevel, TEXT("Prototype_Component_Animator_Monster_") + strName)))
		return E_FAIL;

	/* 피격 박스 기본값. <이름>.json의 hurtbox가 덮어쓴다 */
	m_tHurtBox = { 44.f, 20.f, 76.f, 0.f };

	return S_OK;
}

unique_ptr<CMonster> CMonster::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CMonster>(new CMonster(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CMonster");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CMonster::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CMonster>(new CMonster(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CMonster");
		return nullptr;
	}

	return pInstance;
}
