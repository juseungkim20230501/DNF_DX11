#include "HitReaction.h"

#include "Actor.h"
#include "GameInstance.h"

void CHitReaction::Apply(CActor& Owner, const HIT_REACTION& tReaction, bool_t isLethal)
{
	/* 막타: 땅에서 맞아도 살짝 띄워서 쓰러뜨린다 (던파의 마지막 타 연출). 이후 다운이 끝나면 DEAD */
	HIT_REACTION tApplied = tReaction;
	if (isLethal)
	{
		m_isDying = true;
		tApplied.fLaunch = max(tApplied.fLaunch, DEATH_LAUNCH);
	}
	Apply_Reaction(Owner, tApplied);
}

void CHitReaction::Reset()
{
	m_eState = STATE::NONE;
	m_fStunTime = m_fStateTime = m_fKnockbackSpeed = m_fVelocityZ = 0.f;
	m_isBounced = m_isDying = false;
}

void CHitReaction::Apply_Reaction(CActor& Owner, const HIT_REACTION& tReaction)
{
	/* 붙잡기(부동명왕진): 공중 고정 높이에 피격 자세로 띄워 둔다. 이미 붙잡혀 있으면 시간만 늘림 */
	if (tReaction.fHold > 0.f && tReaction.fLaunch <= 0.f)
	{
		if (STATE::HOLD != m_eState)
		{
			m_fHoldHeight = tReaction.fHoldHeight;
			Change_State(Owner, STATE::HOLD);
		}
		m_fStateTime = max(m_fStateTime, tReaction.fHold);
		return;
	}

	/* 붙잡힌 동안: 띄우기 없는 hit은 데미지만 (자세·위치 그대로). 띄우기 hit은 풀리며 아래 AIR로 날아간다 */
	if (STATE::HOLD == m_eState && tReaction.fLaunch <= 0.f)
		return;

	/* 점프 중에 맞아도 공중 상태로 받는다 (공중에서 HIT 자세로 멈춰 떠 있지 않게) */
	const bool_t isAirborne = (STATE::AIR == m_eState) || Owner.Get_Position().z > 0.f;

	/* 넉백: 새로 맞으면 속도를 덮어쓴다. 히트스톱이 끝난 뒤부터 움직인다 (히트스톱 중에는 Update를 부르지 않음).
	   공중 추가타(이미 떠 있고 띄우기 공격이 아님)는 원작처럼 x는 그대로 두고 z만 살짝 올린다 → 제자리에서 가지고 놀 수 있다 */
	const bool_t isAirFollowUp = isAirborne && (tReaction.fLaunch <= 0.f);
	m_fKnockbackSpeed = isAirFollowUp ? 0.f : tReaction.fPush * tReaction.fAttackerDir;

	/* 띄우기 / 공중 추가타: z 속도를 다시 위로 (launch가 없으면 AIR_HIT_LIFT만큼 살짝) → 떨어지기 전에 이어 칠 수 있다 */
	if (tReaction.fLaunch > 0.f || isAirborne)
	{
		const f32_t fLift = tReaction.fLaunch > 0.f ? tReaction.fLaunch : AIR_HIT_LIFT;
		m_fVelocityZ = max(m_fVelocityZ, fLift);
		if (STATE::AIR != m_eState)
			Change_State(Owner, STATE::AIR);
		else
			m_isBounced = false;		/* 공중에서 다시 맞으면 바운드도 다시 한 번 */
		Owner.Get_Animator()->Play("air", true);
		return;
	}

	/* 누워 있는 대상: 맞아도 다운 유지 (시간은 늘리지 않음 → 무한 다운 방지) */
	if (STATE::DOWN == m_eState)
		return;

	/* 경직: 맞을 때마다 처음부터 다시 센다 (경직 중 추가타 = 콤보가 이어진다).
	   피격 모션은 두 가지를 번갈아 보여서 연타가 같은 그림 반복으로 보이지 않게 한다 */
	m_eState = STATE::HIT;
	m_fStunTime = tReaction.fStun;
	Owner.Get_Animator()->Play((m_iHitCount++ % 2) ? "hit2" : "hit1", true);
}

bool_t CHitReaction::Update(CActor& Owner, f32_t fTimeDelta)
{
	/* 넉백은 반응이 끝나도 남은 속도만큼 미끄러진다 (경직보다 밀리는 시간이 길 수 있음) */
	Update_Knockback(Owner, fTimeDelta);

	switch (m_eState)
	{
	case STATE::HIT:
		m_fStunTime -= fTimeDelta;
		if (m_fStunTime <= 0.f)
			Change_State(Owner, STATE::NONE);
		break;

	case STATE::AIR:
		Update_Air(Owner, fTimeDelta);
		break;

	case STATE::DOWN:
		m_fStateTime -= fTimeDelta;
		if (m_fStateTime <= 0.f)
			Change_State(Owner, m_isDying ? STATE::DEAD : STATE::GETUP);	/* 죽은 채 누워 있다가 막타 없이 쓰러진 경우 대비 */
		break;

	case STATE::GETUP:
		m_fStateTime -= fTimeDelta;
		if (m_fStateTime <= 0.f)
			Change_State(Owner, STATE::NONE);
		break;

	case STATE::HOLD:
		Update_Hold(Owner, fTimeDelta);
		break;

	default:
		break;
	}

	return Is_Active();
}

void CHitReaction::Change_State(CActor& Owner, STATE eState)
{
	m_eState = eState;

	switch (eState)
	{
	case STATE::NONE:
		m_fStunTime = 0.f;		/* 다음 클립은 주인이 정한다 (On_HitReactionEnd) */
		break;

	case STATE::AIR:
		m_isBounced = false;
		Owner.Get_Animator()->Play("air", true);
		break;

	case STATE::DOWN:
		m_fVelocityZ = 0.f;
		m_fStateTime = DOWN_TIME;
		Owner.Get_Animator()->Play("down", true);
		break;

	case STATE::DEAD:
		m_fKnockbackSpeed = 0.f;
		m_fVelocityZ = 0.f;
		Owner.Get_Animator()->Play("down", true);	/* 끝 프레임에서 누운 채 멈춘다 */
		break;

	case STATE::HOLD:
		m_fKnockbackSpeed = 0.f;
		m_fVelocityZ = 0.f;
		Owner.Get_Animator()->Play("hit1", true);		/* 피격 첫 프레임에 고정 (한 프레임 클립) */
		break;

	case STATE::GETUP:
		m_fStateTime = GETUP_TIME;
		m_fKnockbackSpeed = 0.f;
		Owner.Get_Animator()->Play("getup", true);
		break;

	default:
		break;
	}
}

void CHitReaction::Update_Knockback(CActor& Owner, f32_t fTimeDelta)
{
	if (0.f == m_fKnockbackSpeed)
		return;

	float3_t vPosition = Owner.Get_Position();
	vPosition.x = clamp(vPosition.x + m_fKnockbackSpeed * fTimeDelta, g_fFloorLeft, g_fFloorRight);
	Owner.Set_Position(vPosition);

	/* 마찰: 속도 크기를 줄이되 부호가 바뀌기 전에 0에서 멈춘다. 공중은 약하게 (날아가는 느낌) */
	const f32_t fFriction = (STATE::AIR == m_eState) ? AIR_FRICTION : KNOCKBACK_FRICTION;
	const f32_t fSpeed = max(0.f, fabsf(m_fKnockbackSpeed) - fFriction * fTimeDelta);
	m_fKnockbackSpeed = (0.f == fSpeed) ? 0.f : copysignf(fSpeed, m_fKnockbackSpeed);
}

void CHitReaction::Update_Air(CActor& Owner, f32_t fTimeDelta)
{
	float3_t vPosition = Owner.Get_Position();
	m_fVelocityZ -= GRAVITY * fTimeDelta;
	vPosition.z += m_fVelocityZ * fTimeDelta;

	if (vPosition.z <= 0.f)
	{
		vPosition.z = 0.f;
		const f32_t fImpact = -m_fVelocityZ;

		/* 막타: 바닥에 닿는 순간 DEAD (몬스터는 여기서 터진다) */
		if (m_isDying)
		{
			Owner.Set_Position(vPosition);
			Change_State(Owner, STATE::DEAD);
			return;
		}

		/* 첫 착지가 충분히 빠르면 한 번 튕긴다 (던파의 바운드). 두 번째 착지에서 다운 */
		if (!m_isBounced && fImpact >= BOUNCE_MIN_SPEED)
		{
			m_isBounced = true;
			m_fVelocityZ = fImpact * BOUNCE_RATIO;
			m_fKnockbackSpeed *= 0.5f;
			Owner.Get_Animator()->Play("bounce", true);
		}
		else
		{
			Owner.Set_Position(vPosition);
			Change_State(Owner, STATE::DOWN);
			return;
		}
	}

	Owner.Set_Position(vPosition);
}

void CHitReaction::Update_Hold(CActor& Owner, f32_t fTimeDelta)
{
	/* 고정 높이까지 올라가서 머문다. 시간이 끝나면 그대로 떨어진다 (AIR, z 속도 0) */
	float3_t vPosition = Owner.Get_Position();
	vPosition.z = min(m_fHoldHeight, vPosition.z + HOLD_RISE_SPEED * fTimeDelta);
	Owner.Set_Position(vPosition);

	m_fStateTime -= fTimeDelta;
	if (m_fStateTime <= 0.f)
	{
		m_fVelocityZ = 0.f;
		Change_State(Owner, STATE::AIR);
	}
}
