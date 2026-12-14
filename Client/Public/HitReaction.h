#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

class CActor;

/* 맞았을 때 받는 반응 값 (공격 데이터 HIT_DESC에서 나온다) */
typedef struct tagHitReaction
{
	f32_t fStun = {};				/* 경직: 피격 모션으로 행동 불가 시간 */
	f32_t fHitStop = {};			/* 히트스톱: 이만큼 멈춘다 (때린 쪽도 같은 값으로 멈춤) */
	f32_t fPush = {};				/* 넉백 처음 속도 px/s (때린 쪽이 바라보는 방향으로) */
	f32_t fLaunch = {};				/* 띄우기 처음 z 속도 px/s (0 = 안 띄움) */
	f32_t fAttackerDir = { 1.f };	/* 때린 쪽이 바라보는 방향 → 맞은 쪽은 그 반대를 본다 */
	int32_t iDamage = {};			/* HP에서 뺀다 (CActor::Take_Hit) */
	f32_t fFreeze = {};				/* 빙결 시간 (CActor::Take_Hit) */
	const struct tagEffectDesc* pFreezeBack = { nullptr };	/* 얼음 덩어리 뒤판 (몸 뒤) */
	const struct tagEffectDesc* pFreezeFront = { nullptr };	/* 앞판 (몸 앞, 하이라이트) */
	const struct tagEffectDesc* pFreezeBreak = { nullptr };	/* 풀릴 때 깨지는 이펙트 */
	string strFreezeEffect;			/* 위 세 이펙트의 이름 앞부분 (네트워크로 보낼 때: 받는 쪽이 자기 표에서 다시 찾는다) */
	f32_t fBlackout = {};			/* 검은 실루엣 시간 */
	f32_t fHold = {};				/* 붙잡기: 이 시간 동안 공중 fHoldHeight에 피격 자세로 고정 */
	f32_t fHoldHeight = {};
	bool_t isSuperHold = { false };	/* 슈퍼아머 무시 */
} HIT_REACTION;

/* 피격 반응 상태 기계 (플레이어·몬스터 공통, CActor가 멤버로 가진다).
   반응 중(Is_Active)에는 주인이 자기 행동(AI·입력)을 멈춘다.
     맞음 → HIT ─경직 끝→ NONE
     (띄우기 hit, 공중에서 맞음, 점프 중 맞음) → AIR ─착지→ (한 번 튕김) → DOWN ─시간→ GETUP(무적) → NONE
     (hold hit) → HOLD(공중 고정, 피격 자세) ─launch hit→ AIR / ─시간 끝→ AIR(떨어짐)
     막타(HP 0) → 땅에 있어도 DEATH_LAUNCH로 띄움 → AIR ─착지(바운드 없음)→ DEAD (down 클립으로 누움. 그 뒤는 주인이 정한다)
   주인 애니메이터에 hit1 / hit2 / air / bounce / down / getup 클립이 있어야 한다 */
class CHitReaction final
{
public:
	enum class STATE { NONE, HIT, AIR, DOWN, GETUP, DEAD, HOLD, END };

	static constexpr f32_t KNOCKBACK_FRICTION = { 1500.f };	/* 넉백 감속 px/s² (바닥) */
	static constexpr f32_t AIR_FRICTION = { 500.f };			/* 공중 넉백 감속 px/s² (바닥보다 약하게 → 날아가는 느낌은 남기고 추가타는 닿게) */
	static constexpr f32_t GRAVITY = { 2000.f };				/* 공중 z 가속 px/s² (플레이어 점프와 같은 값) */
	static constexpr f32_t AIR_HIT_LIFT = { 350.f };			/* 공중에서 launch 0인 공격에 맞을 때 다시 올려 주는 z 속도 */
	static constexpr f32_t BOUNCE_RATIO = { 0.35f };			/* 첫 착지 때 튕기는 속도 비율 */
	static constexpr f32_t BOUNCE_MIN_SPEED = { 500.f };		/* 이보다 느리게 떨어지면 튕기지 않는다 */
	static constexpr f32_t DOWN_TIME = { 0.9f };				/* 누워 있는 시간 */
	static constexpr f32_t GETUP_TIME = { 0.35f };			/* 일어나는 시간 (이 동안은 안 맞는다) */
	static constexpr f32_t DOWN_HURT_HEIGHT = { 0.35f };		/* 누운 동안 피격 박스 키 배율 */
	static constexpr f32_t DEATH_LAUNCH = { 450.f };			/* 막타 최소 띄우기 z 속도 (쓰러지는 연출) */
	static constexpr f32_t HOLD_RISE_SPEED = { 500.f };		/* 붙잡힐 때 고정 높이까지 올라가는 속도 px/s */

public:
	/* 반응 시작·갱신. 방향 전환·히트스톱은 CActor::Take_Hit이 먼저 처리한다 */
	void Apply(CActor& Owner, const HIT_REACTION& tReaction, bool_t isLethal);
	/* 반응을 모두 버리고 NONE (부활) */
	void Reset();
	/* 매 프레임 (히트스톱 중에는 부르지 않는다). 반응 중이면 true */
	bool_t Update(CActor& Owner, f32_t fTimeDelta);

	STATE Get_State() const { return m_eState; }
	bool_t Is_Active() const { return STATE::NONE != m_eState; }
	bool_t Is_Invincible() const { return STATE::GETUP == m_eState; }
	f32_t Get_HurtHeightScale() const { return (STATE::DOWN == m_eState || STATE::DEAD == m_eState) ? DOWN_HURT_HEIGHT : 1.f; }

	/* 디버그 표시용 */
	f32_t Get_StunTime() const { return m_fStunTime; }
	f32_t Get_StateTime() const { return m_fStateTime; }
	f32_t Get_VelocityZ() const { return m_fVelocityZ; }

private:
	STATE m_eState = { STATE::NONE };
	f32_t m_fStunTime = {};			/* HIT: 남은 경직 */
	f32_t m_fStateTime = {};		/* DOWN·GETUP 남은 시간 */
	f32_t m_fKnockbackSpeed = {};	/* x 속도 (부호 = 방향). 바닥에서 마찰로 0까지 줄어든다 */
	f32_t m_fVelocityZ = {};		/* 공중 z 속도 (위 +) */
	bool_t m_isBounced = { false };	/* 이번 공중 상태에서 이미 한 번 튕겼나 */
	uint32_t m_iHitCount = {};		/* 피격 모션 hit1/hit2 번갈아 쓰기 */
	bool_t m_isDying = { false };		/* 막타를 맞았다 → 다운이 끝나면 DEAD */
	f32_t m_fHoldHeight = {};		/* HOLD: 고정 높이 */

private:
	void Apply_Reaction(CActor& Owner, const HIT_REACTION& tReaction);
	void Change_State(CActor& Owner, STATE eState);
	void Update_Knockback(CActor& Owner, f32_t fTimeDelta);
	void Update_Air(CActor& Owner, f32_t fTimeDelta);
	void Update_Hold(CActor& Owner, f32_t fTimeDelta);
};

NS_END
