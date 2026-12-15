#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

class CActor;
class CPlayer;
class CMonster;

/* 필드 레벨 한 방에 있는 캐릭터 목록. 레벨이 가지고, 판정(CCombatResolver)·네트워크(CFieldNetwork)·개발 도구가 같이 읽고 고친다.
   - Players: [iLocalPlayer]만 키보드를 읽는다. 나머지는 원격(네트워크로 받은 위치를 보여 줌)
   - Monsters: 레벨 데이터 순서로 만든다(네트워크 번호 = 그 순서). 죽어서 사라지면 레벨이 뺀다
   - PlayerActors: 몬스터 AI가 노리는 대상 = Players와 같은 객체 (몬스터가 이 벡터를 가리키므로 레벨보다 짧게 살면 안 됨) */
typedef struct tagFieldActors
{
	vector<shared_ptr<CPlayer>> Players;
	vector<shared_ptr<CActor>> Monsters;
	vector<shared_ptr<CActor>> PlayerActors;
	uint32_t iLocalPlayer = {};

	shared_ptr<CPlayer> Get_LocalPlayer() const { return iLocalPlayer < Players.size() ? Players[iLocalPlayer] : nullptr; }
	/* 판정 결과의 대상 포인터 → 몬스터 (몬스터가 아니면 nullptr = 플레이어가 맞음) */
	shared_ptr<CMonster> Find_Monster(const CActor* pActor) const;
	/* 네트워크 번호 → 살아 있는 몬스터 */
	shared_ptr<CMonster> Find_NetMonster(uint8_t iID) const;
	/* 네트워크 번호 → 원격 플레이어 */
	shared_ptr<CPlayer> Find_RemotePlayer(uint32_t iPlayerID) const;
} FIELD_ACTORS;

NS_END
