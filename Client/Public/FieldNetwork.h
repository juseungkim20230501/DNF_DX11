#pragma once

#include "Client_Defines.h"
#include "FieldActors.h"
#include "NetSync.h"
#include "Actor.h"

NS_BEGIN(Client)

/* 필드 레벨의 네트워크 동기화 (CNetSync가 받은·보낼 데이터 ↔ 이 방의 캐릭터).
   - 원격 플레이어: 같은 장소에 온 사람 생성, 나간 사람 삭제, 보간한 위치·동작 적용
   - 몬스터: 방장이면 상태를 보내고, 아니면 받은 상태를 꼭두각시에 적용
   - 방장: 다른 사람이 보낸 HIT를 판정 결과 목록으로 바꿔 준다 (CCombatResolver가 받아 적용)
   레벨 Update 안에서 순서대로 부른다: Sync_* (판정 전) → Send_* (프레임 끝) */
class CFieldNetwork final
{
public:
	/* 원격 플레이어를 만드는 일은 레벨이 한다 (레이어·방 규칙) */
	using SPAWN_REMOTE = function<shared_ptr<CPlayer>(uint32_t iPlayerID, const float3_t& vPosition, f32_t fDir)>;

	void Bind(FIELD_ACTORS* pActors, SPAWN_REMOTE SpawnRemote) { m_pActors = pActors; m_SpawnRemote = std::move(SpawnRemote); }

	void Sync_RemotePlayers(f32_t fTimeDelta);
	void Sync_Monsters(f32_t fTimeDelta);		/* 방장 판단, 방장이 아니면 받은 몬스터 상태 적용 */
	void Add_NetHitEvents(vector<CActor::HIT_EVENT>& Events);	/* 방장: 받은 HIT → 판정 결과 목록에 넣기 */
	void Send_LocalState();
	void Send_MonsterState();					/* 방장: 몬스터 상태 보내기 */

	bool_t Is_MonsterHost() const { return m_isMonsterHost; }	/* 오프라인·혼자면 항상 true */

private:
	FIELD_ACTORS* m_pActors = { nullptr };
	SPAWN_REMOTE m_SpawnRemote;
	bool_t m_isMonsterHost = { true };
	vector<CNetSync::MONSTER_POSE> m_MonsterPoses;	/* 프레임마다 재사용 */
	vector<CNetSync::ACTION_EVENT> m_Actions;		/* 프레임마다 재사용 */
};

NS_END
