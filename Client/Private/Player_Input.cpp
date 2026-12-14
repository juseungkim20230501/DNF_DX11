#include "Player_Input.h"

#include "GameInstance.h"


CKeyConfig::CKeyConfig()
{
	/* 던파 기본 배치: 방향키 이동, X 공격, C 점프, A S D F G H 퀵슬롯. 백스텝은 임시로 Z */
	m_byKeys[ETOUI(ACTION::LEFT)] = DIK_LEFT;
	m_byKeys[ETOUI(ACTION::RIGHT)] = DIK_RIGHT;
	m_byKeys[ETOUI(ACTION::UP)] = DIK_UP;
	m_byKeys[ETOUI(ACTION::DOWN)] = DIK_DOWN;
	m_byKeys[ETOUI(ACTION::ATTACK)] = DIK_X;
	m_byKeys[ETOUI(ACTION::JUMP)] = DIK_C;
	m_byKeys[ETOUI(ACTION::BACKSTEP)] = DIK_Z;
	m_byKeys[ETOUI(ACTION::SLOT_0)] = DIK_A;
	m_byKeys[ETOUI(ACTION::SLOT_1)] = DIK_S;
	m_byKeys[ETOUI(ACTION::SLOT_2)] = DIK_D;
	m_byKeys[ETOUI(ACTION::SLOT_3)] = DIK_F;
	m_byKeys[ETOUI(ACTION::SLOT_4)] = DIK_G;
	m_byKeys[ETOUI(ACTION::SLOT_5)] = DIK_H;
}

PLAYER_INPUT CKeyConfig::Build() const
{
	PLAYER_INPUT tInput{};

	/* 디버그 도구 입력창에 타이핑 중이면 입력 장치가 키보드를 비워서 준다 (CMainApp → Set_InputCapture) */
	CGameInstance& GameInstance = CGameInstance::Get();

	for (uint32_t i = 0; i < ETOUI(ACTION::END); ++i)
	{
		if (GameInstance.Key_Pressing(m_byKeys[i]))
			tInput.iHeld |= (1u << i);
		if (GameInstance.Key_Down(m_byKeys[i]))
			tInput.iPressed |= (1u << i);
	}

	return tInput;
}
