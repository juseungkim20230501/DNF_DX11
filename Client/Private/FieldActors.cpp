#include "FieldActors.h"

#include "Player.h"
#include "Monster.h"

shared_ptr<CMonster> FIELD_ACTORS::Find_Monster(const CActor* pActor) const
{
	for (auto& pMonster : Monsters)
	{
		if (pMonster.get() == pActor)
			return static_pointer_cast<CMonster>(pMonster);
	}
	return nullptr;
}

shared_ptr<CMonster> FIELD_ACTORS::Find_NetMonster(uint8_t iID) const
{
	for (auto& pActor : Monsters)
	{
		auto pMonster = static_pointer_cast<CMonster>(pActor);
		if (pMonster->Get_NetID() == iID && !pMonster->Is_Dead())
			return pMonster;
	}
	return nullptr;
}

shared_ptr<CPlayer> FIELD_ACTORS::Find_RemotePlayer(uint32_t iPlayerID) const
{
	for (auto& pPlayer : Players)
	{
		if (!pPlayer->Is_Local() && pPlayer->Get_PlayerID() == iPlayerID)
			return pPlayer;
	}
	return nullptr;
}
