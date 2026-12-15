#pragma once

#include "Client_Defines.h"
#include "FieldActors.h"
#include "Actor.h"
#include <deque>

NS_BEGIN(Client)

class CFieldNetwork;
class CDamageFont;
class CHitEffect;
class CMonsterHud;

/* 필드 레벨의 판정 모으기 + 결과 적용 (레벨 Update에서 한 번).
   모으기: 각 클라는 자기 플레이어에 관한 것만 판정한다 (로컬 플레이어 → 몬스터, 몬스터 → 로컬 플레이어).
          원격 플레이어 공격은 모양(투사체 감속·폭발)만 돌리고 결과는 버린다. 몬스터 방장이면 남이 보낸 HIT도 결과에 넣는다.
   적용: 피격 반응(방장 아님 = 예측 + HIT 전송) · 히트스톱 · 피격 이펙트 · 데미지 숫자 · 몬스터 HP 막대 · 결과창 기록 · 디버그 로그 */
class CCombatResolver final
{
public:
	typedef struct tagCombatBindings
	{
		FIELD_ACTORS* pActors = { nullptr };
		CFieldNetwork* pNetwork = { nullptr };
		shared_ptr<CDamageFont> pDamageFont;		/* 없으면 안 띄움 */
		shared_ptr<CHitEffect> pHitEffect;
		shared_ptr<CMonsterHud> pMonsterHud;
	} COMBAT_BINDINGS;

	/* 결과창 기록 (내 것만. 파티원 것은 각자 보낸 DUNGEON_RESULT로) */
	typedef struct tagCombatStats
	{
		uint32_t iDealtDamage = {}, iDealtHits = {}, iTakenDamage = {};
	} COMBAT_STATS;

	void Bind(const COMBAT_BINDINGS& Bindings) { m_tBind = Bindings; }
	void Update(f32_t fTimeDelta);
	void Forget(const CActor* pActor) { m_HitFlash.erase(pActor); }	/* 사라진 몬스터 */

	const COMBAT_STATS& Get_Stats() const { return m_tStats; }

	/* 개발 도구 (박스 표시·Debug 창) */
	const map<const CActor*, f32_t>& Get_HitFlash() const { return m_HitFlash; }
	const deque<string>& Get_HitLog() const { return m_HitLog; }
	uint32_t Get_HitCount() const { return m_iHitCount; }

private:
	COMBAT_BINDINGS m_tBind;
	COMBAT_STATS m_tStats;
	vector<CActor::HIT_EVENT> m_Events, m_RemoteEvents;		/* 프레임마다 재사용 */
	vector<shared_ptr<CActor>> m_LocalPlayers;

	map<const CActor*, f32_t> m_HitFlash;	/* 맞은 액터별 피격 박스 깜빡임 남은 시간 */
	deque<string> m_HitLog;
	uint32_t m_iHitCount = {};

private:
	size_t Collect();						/* 반환 = 내 화면 판정 수 (그 뒤는 남이 보낸 HIT) */
	void Spawn_HitEffects(size_t iNumLocalEvents);
	void Apply(const CActor::HIT_EVENT& Event, bool_t isNetHit);
	static HIT_REACTION Make_Reaction(const CActor::HIT_EVENT& Event);
};

NS_END
