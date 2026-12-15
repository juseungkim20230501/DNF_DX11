#include "FieldNetwork.h"

#include "Player.h"
#include "Monster.h"

void CFieldNetwork::Sync_RemotePlayers(f32_t fTimeDelta)
{
	CNetSync& Net = CNetSync::Get();

	/* 1) 나갔거나 다른 장소(레벨·인스턴스)로 간 사람의 캐릭터를 지운다 (Set_Dead → 레이어가 다음 Update 뒤에 뺀다) */
	for (size_t i = m_pActors->Players.size(); i-- > 0;)
	{
		const shared_ptr<CPlayer> pPlayer = m_pActors->Players[i];
		if (pPlayer->Is_Local())
			continue;

		const CNetSync::MEMBER* pMember = as_const(Net).Find_Member(static_cast<uint16_t>(pPlayer->Get_PlayerID()));
		if (Net.Is_Online() && pMember && Net.Is_SamePlace(*pMember))
			continue;

		pPlayer->Set_Dead();
		m_pActors->PlayerActors.erase(remove(m_pActors->PlayerActors.begin(), m_pActors->PlayerActors.end(), pPlayer), m_pActors->PlayerActors.end());
		m_pActors->Players.erase(m_pActors->Players.begin() + i);
	}

	/* 2) 같은 장소에 있는데 아직 캐릭터가 없는 사람 → 받은 위치에 만든다 */
	if (Net.Is_Online())
	{
		for (const auto& Member : Net.Get_Members())
		{
			if (!Net.Is_SamePlace(Member))
				continue;

			const bool_t isExist = any_of(m_pActors->Players.begin(), m_pActors->Players.end(), [&Member](const shared_ptr<CPlayer>& pPlayer)
				{ return !pPlayer->Is_Local() && pPlayer->Get_PlayerID() == Member.iID; });
			if (isExist)
				continue;

			CNetSync::REMOTE_POSE Pose;
			if (Net.Sample_Pose(Member.iID, Pose))
				m_SpawnRemote(Member.iID, Pose.vPos, Pose.fDir);
		}
	}

	/* 3) 원격 캐릭터에 보간한 위치·애니메이션 적용, 그릴 시각이 된 동작 시작 적용, 이펙트 진행 */
	for (auto& pPlayer : m_pActors->Players)
	{
		if (pPlayer->Is_Local())
			continue;

		const uint16_t iID = static_cast<uint16_t>(pPlayer->Get_PlayerID());
		CNetSync::REMOTE_POSE Pose;
		if (Net.Sample_Pose(iID, Pose))
		{
			pPlayer->Apply_NetPose(Pose.vPos, Pose.fDir, Pose.strClip, Pose.fClipTime, Pose.isHittable);
			pPlayer->Apply_NetBuffs(Pose.Buffs.data(), static_cast<uint32_t>(Pose.Buffs.size()));
		}

		m_Actions.clear();
		Net.Pop_DueActions(iID, m_Actions);
		for (auto& Action : m_Actions)
			pPlayer->Apply_NetAction(Action.strAction, Action.isCancel);

		pPlayer->Update_Remote(fTimeDelta);
	}

	/* 목록이 바뀌었을 수 있으니 로컬 번호를 다시 맞춘다 */
	for (uint32_t i = 0; i < m_pActors->Players.size(); ++i)
		if (m_pActors->Players[i]->Is_Local())
			m_pActors->iLocalPlayer = i;
}

void CFieldNetwork::Sync_Monsters(f32_t fTimeDelta)
{
	CNetSync& Net = CNetSync::Get();

	/* 1) 방장이 바뀌었으면 몬스터를 꼭두각시 ↔ AI로 전환 */
	const bool_t isHost = Net.Is_MonsterHost();
	if (isHost != m_isMonsterHost)
	{
		m_isMonsterHost = isHost;
		for (auto& pActor : m_pActors->Monsters)
			static_pointer_cast<CMonster>(pActor)->Set_Puppet(!isHost);
	}
	if (isHost)
		return;

	/* 2) 방장이 보낸 상태를 0.1초 늦은 시점으로 보간해 적용. 아직 못 받았으면 마지막 모습 그대로 */
	if (Net.Sample_Monsters(Net.Get_MonsterHostID(), m_MonsterPoses))
	{
		const shared_ptr<CPlayer> pLocal = m_pActors->Get_LocalPlayer();
		CEffectTable* pEffects = pLocal ? &pLocal->Get_EffectTable() : nullptr;

		for (auto& pActor : m_pActors->Monsters)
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

	for (auto& pActor : m_pActors->Monsters)
		static_pointer_cast<CMonster>(pActor)->Update_Puppet(fTimeDelta);
}

void CFieldNetwork::Send_MonsterState()
{
	CNetSync& Net = CNetSync::Get();
	if (!m_isMonsterHost || !Net.Is_Online())
		return;

	vector<NET_MONSTER> Monsters;
	for (auto& pActor : m_pActors->Monsters)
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

void CFieldNetwork::Add_NetHitEvents(vector<CActor::HIT_EVENT>& Events)
{
	vector<CNetSync::NET_HIT> Hits;
	CNetSync::Get().Pop_Hits(Hits);
	if (!m_isMonsterHost)
		return;		/* 방장이 아니면 버린다 (방장이 바뀌는 순간 잠깐 겹칠 수 있음) */

	for (auto& Hit : Hits)
	{
		/* 때린 사람 = 그 번호의 원격 플레이어. hit 데이터는 그 사람의 동작 표(같은 직업 데이터)에서 찾는다 */
		const shared_ptr<CPlayer> pAttacker = m_pActors->Find_RemotePlayer(Hit.iSenderID);
		const shared_ptr<CMonster> pMonster = m_pActors->Find_NetMonster(Hit.iMonsterID);
		if (!pAttacker || !pMonster || !pMonster->Is_Hittable())
			continue;

		const ACTION_DESC* pDesc = pAttacker->Find_Action(Hit.strAction);
		if (!pDesc || Hit.iHit >= pDesc->Hits.size())
			continue;

		const HIT_DESC& Desc = pDesc->Hits[Hit.iHit];
		Events.push_back(CActor::HIT_EVENT{ pAttacker.get(), pMonster.get(), Hit.strAction, Hit.iHit, 0,
			Desc.fStun, Desc.fHitStop, Desc.fPush, Desc.fLaunch, Desc.iDamage, Hit.fDir, Hit.isProjectile, &Desc });
	}
}

void CFieldNetwork::Send_LocalState()
{
	const shared_ptr<CPlayer> pPlayer = m_pActors->Get_LocalPlayer();
	if (!pPlayer)
		return;

	/* 이번 프레임에 시작한 동작: 바로 보낸다 (STATE보다 먼저 → 받는 쪽에서 같은 시각이면 동작이 먼저 걸림) */
	vector<CPlayer::STARTED_ACTION> Started;
	pPlayer->Pop_StartedActions(Started);
	for (auto& Action : Started)
		CNetSync::Get().Send_Action(Action.strName, Action.isCancel);

	/* 버프 상태 (나중에 내 화면에 들어온 사람도 문양이 보이게) */
	array<NET_BUFF, MAX_NET_BUFFS> Buffs = {};
	const vector<CActor::BUFF>& MyBuffs = pPlayer->Get_Buffs();
	for (size_t i = 0; i < MyBuffs.size() && i < Buffs.size(); ++i)
	{
		Copy_Name(Buffs[i].szAction, sizeof(Buffs[i].szAction), MyBuffs[i].strAction.c_str());
		Buffs[i].iStacks = static_cast<uint8_t>(min(MyBuffs[i].iStacks, 255u));
		Buffs[i].iTimeDs = static_cast<uint16_t>(clamp(MyBuffs[i].fTime * 10.f + 0.5f, 1.f, 65535.f));
	}

	const shared_ptr<CAnimator> pAnimator = pPlayer->Get_Animator();
	CNetSync::Get().Send_LocalState(pPlayer->Get_Position(), pPlayer->Get_Dir(),
		pAnimator->Get_ClipName(), pAnimator->Get_ClipTime(), pPlayer->Is_Hittable(), pPlayer->Get_HP(), pPlayer->Get_MaxHP(), Buffs);
}
