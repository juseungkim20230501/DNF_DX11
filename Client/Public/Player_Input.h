#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

/* 캐릭터가 받는 입력은 "키"가 아니라 "행동"이다.
   키 배치(CKeyConfig)와 캐릭터 로직을 떼어 놓아야 원격 플레이어·키 변경·커맨드 판정이 같은 방식으로 들어온다. */
enum class ACTION : uint32_t
{
	LEFT, RIGHT, UP, DOWN,
	ATTACK, JUMP, BACKSTEP,
	SLOT_0, SLOT_1, SLOT_2, SLOT_3, SLOT_4, SLOT_5,		/* 퀵슬롯 키. 어떤 스킬인지는 CQuickSlot이 정한다 */
	END
};

static constexpr uint32_t QUICKSLOT_COUNT = { ETOUI(ACTION::SLOT_5) - ETOUI(ACTION::SLOT_0) + 1 };

typedef struct tagPlayerInput
{
	uint32_t iHeld = {};		/* 누르고 있는 행동 비트 */
	uint32_t iPressed = {};		/* 이번 프레임에 새로 눌린 행동 비트 */

	bool_t Is_Held(ACTION eAction) const { return 0 != (iHeld & (1u << ETOUI(eAction))); }
	bool_t Is_Pressed(ACTION eAction) const { return 0 != (iPressed & (1u << ETOUI(eAction))); }
} PLAYER_INPUT;

/* 키 → 행동 배치. 로컬 플레이어만 가진다 */
class CKeyConfig final
{
public:
	CKeyConfig();

public:
	PLAYER_INPUT Build() const;

	uint8_t Get_Key(ACTION eAction) const { return m_byKeys[ETOUI(eAction)]; }
	void Set_Key(ACTION eAction, uint8_t byKey) { m_byKeys[ETOUI(eAction)] = byKey; }

private:
	uint8_t m_byKeys[ETOUI(ACTION::END)] = {};
};

NS_END
