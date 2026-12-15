#include "CombatResolver.h"

#include "FieldNetwork.h"
#include "NetSync.h"
#include "Player.h"
#include "Monster.h"
#include "DamageFont.h"
#include "HitEffect.h"
#include "MonsterHud.h"

void CCombatResolver::Update(f32_t fTimeDelta)
{
	for (auto iter = m_HitFlash.begin(); iter != m_HitFlash.end();)
	{
		iter->second -= fTimeDelta;
		iter = (iter->second <= 0.f) ? m_HitFlash.erase(iter) : next(iter);
	}

	const size_t iNumLocalEvents = Collect();
	Spawn_HitEffects(iNumLocalEvents);

	for (size_t i = 0; i < m_Events.size(); ++i)
		Apply(m_Events[i], i >= iNumLocalEvents);
}

size_t CCombatResolver::Collect()
{
	FIELD_ACTORS& Actors = *m_tBind.pActors;
	m_Events.clear();
	m_RemoteEvents.clear();
	m_LocalPlayers.clear();

	/* 판정은 각 클라가 자기 플레이어에 관한 것만 한다 (네트워크: 판정한 클라가 결과를 보낸다)
	   - 로컬 플레이어의 공격 → 몬스터
	   - 몬스터의 공격 → 로컬 플레이어 (원격 플레이어가 맞는 건 그 플레이어의 클라가 판정) */
	for (auto& pPlayer : Actors.Players)
	{
		if (!pPlayer->Is_Local())
			continue;
		pPlayer->Check_Hits(Actors.Monsters, m_Events);
		m_LocalPlayers.push_back(pPlayer);
	}
	for (auto& pMonster : Actors.Monsters)
		pMonster->Check_Hits(m_LocalPlayers, m_Events);

	/* 원격 플레이어의 공격도 판정은 돌리되 결과는 버린다 (데미지는 그 플레이어의 클라가 적용).
	   돌리는 이유 = 투사체 모양: 귀문반 구체가 몬스터에 닿으면 느려지고, 수명이 끝나면 폭발 투사체가 이어 나오는 처리가 판정 안에 있다 */
	for (auto& pPlayer : Actors.Players)
	{
		if (!pPlayer->Is_Local())
			pPlayer->Check_Hits(Actors.Monsters, m_RemoteEvents);
	}

	/* 몬스터 방장: 다른 사람이 보낸 HIT도 내 판정 결과처럼 적용 (때린 사람 화면 기준 판정이므로 위치를 다시 검사하지 않음) */
	const size_t iNumLocalEvents = m_Events.size();
	if (m_tBind.pNetwork)
		m_tBind.pNetwork->Add_NetHitEvents(m_Events);

	return iNumLocalEvents;
}

void CCombatResolver::Spawn_HitEffects(size_t iNumLocalEvents)
{
	/* 피격 이펙트: 내 화면에서 판정한 것만 (내 공격·나를 때린 몬스터 + 원격 플레이어 공격은 모양만).
	   다른 사람이 보낸 HIT(방장만 받음)는 같은 타격을 원격 판정으로 이미 띄웠으므로 빼서 두 번 뜨지 않게 */
	if (!m_tBind.pHitEffect)
		return;

	static const vector<string> NO_FX;
	auto Spawn = [&](const CActor::HIT_EVENT& Event)
	{
		m_tBind.pHitEffect->Add(Event.pTarget->Get_HurtBox(), Event.fDir, Event.pHit ? Event.pHit->HitFx : NO_FX);

		/* 맞힌 소리: hit 데이터 hit_sound > 때린 캐릭터 기본 소리. "none" = 없음 */
		const string strSound = (Event.pHit && !Event.pHit->strHitSound.empty()) ? Event.pHit->strHitSound
			: (Event.pAttacker ? Event.pAttacker->Get_HitSound() : string());
		if ("none" != strSound)
			Event.pTarget->Play_SoundHere(strSound);
	};

	for (size_t i = 0; i < iNumLocalEvents; ++i)
		Spawn(m_Events[i]);
	for (auto& Event : m_RemoteEvents)
		Spawn(Event);
}

HIT_REACTION CCombatResolver::Make_Reaction(const CActor::HIT_EVENT& Event)
{
	/* 맞은 쪽 = 경직 + 히트스톱(떨림) + 넉백·띄우기 + hit 데이터의 추가 효과(빙결·검은 실루엣·붙잡기) */
	HIT_REACTION tReaction{};
	tReaction.fStun = Event.fStun;
	tReaction.fHitStop = Event.fHitStop;
	tReaction.fPush = Event.fPush;
	tReaction.fLaunch = Event.fLaunch;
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
			/* 얼음 이펙트는 때린 쪽 이펙트 표에 있다 */
			CEffectTable& Effects = Event.pAttacker->Get_EffectTable();
			tReaction.pFreezeBack = Effects.Find(Event.pHit->strFreezeEffect + "_back");
			tReaction.pFreezeFront = Effects.Find(Event.pHit->strFreezeEffect + "_front");
			tReaction.pFreezeBreak = Effects.Find(Event.pHit->strFreezeEffect + "_break");
			tReaction.strFreezeEffect = Event.pHit->strFreezeEffect;
		}
	}

	return tReaction;
}

void CCombatResolver::Apply(const CActor::HIT_EVENT& Event, bool_t isNetHit)
{
	FIELD_ACTORS& Actors = *m_tBind.pActors;
	const HIT_REACTION tReaction = Make_Reaction(Event);

	/* 대상이 몬스터인가 (아니면 로컬 플레이어가 맞음) */
	const shared_ptr<CMonster> pMonster = Actors.Find_Monster(Event.pTarget);
	const CActor* pLocal = Actors.Get_LocalPlayer().get();
	const bool_t isMine = !isNetHit && Event.pAttacker == pLocal;		/* 내가 때림 */

	/* 데미지 숫자: 맞은 쪽 피격 박스 위 (반응으로 박스가 낮아지기 전 위치) */
	if (m_tBind.pDamageFont)
	{
		const BOX3 tHurt = Event.pTarget->Get_HurtBox();
		const float3_t vHead((tHurt.vMin.x + tHurt.vMax.x) * 0.5f, Event.pTarget->Get_Position().y, tHurt.vMax.z + 10.f);
		m_tBind.pDamageFont->Add(vHead, tReaction.iDamage, pMonster ? CDamageFont::STYLE::MONSTER : CDamageFont::STYLE::PLAYER);
	}

	/* 결과창 기록: 내가 준 데미지·히트, 내가 받은 데미지 / 몬스터 HP 막대: 내가 때린 몬스터 */
	if (pMonster && isMine)
	{
		m_tStats.iDealtDamage += static_cast<uint32_t>(max(0, tReaction.iDamage));
		++m_tStats.iDealtHits;
		if (m_tBind.pMonsterHud)
			m_tBind.pMonsterHud->Set_Target(pMonster);
	}
	if (!pMonster && Event.pTarget == pLocal)
		m_tStats.iTakenDamage += static_cast<uint32_t>(max(0, tReaction.iDamage));

	/* 방장이 아닌데 내가 몬스터를 때렸다: 몬스터 HP·반응의 최종 결과는 방장이 정하므로 방장에게 알린다.
	   동시에 내 화면에서는 반응을 예측해 바로 보여 준다 (방장 결과는 왕복 + 0.1초 뒤에 오므로 기다리면 늦게 느껴짐).
	   막타는 예측하지 않는다: 내 화면에서 먼저 죽였는데 방장 쪽에서 안 죽으면(기상 무적 등) 되살릴 수 없으므로 → 쓰러지는 연출은 방장 결과로 */
	const bool_t isHost = !m_tBind.pNetwork || m_tBind.pNetwork->Is_MonsterHost();
	if (pMonster && !isHost)
	{
		CNetSync::Get().Send_Hit(pMonster->Get_NetID(), static_cast<uint8_t>(Event.iHit), Event.isProjectile, Event.fDir, Event.strAction);

		HIT_REACTION tPredict = tReaction;
		tPredict.iDamage = min(tPredict.iDamage, max(0, pMonster->Get_HP() - 1));
		pMonster->Predict_Hit(tPredict);
	}
	else
		Event.pTarget->Take_Hit(tReaction);

	/* 때린 쪽 = 같은 시간 히트스톱. 한 프레임에 여러 대상을 맞혀도 가장 긴 값 한 번만 멈춘다 (Apply_HitStop이 max).
	   투사체·남이 보낸 HIT는 때린 캐릭터를 멈추지 않는다 */
	if (!Event.isProjectile && !isNetHit)
		Event.pAttacker->Apply_HitStop(Event.fHitStop);

	/* 개발 도구: 피격 박스 깜빡임 + 최근 로그 */
	m_HitFlash[Event.pTarget] = 0.2f;
	char szLog[128] = {};
	sprintf_s(szLog, "#%u %s hit%u f%u -> %s -%d (HP %d)%s", ++m_iHitCount, Event.strAction.c_str(), Event.iHit, Event.iFrame,
		pMonster ? "monster" : "player", tReaction.iDamage, Event.pTarget->Get_HP(), Event.pTarget->Is_Alive() ? "" : " KO");
	m_HitLog.push_front(szLog);
	if (m_HitLog.size() > 6)
		m_HitLog.pop_back();
}
