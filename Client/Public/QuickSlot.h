#pragma once

#include "Player_Input.h"

NS_BEGIN(Client)

/* 퀵슬롯: 슬롯 번호 → 스킬 ID.
   플레이어마다 배치가 다르므로 네트워크로는 슬롯이 아니라 스킬 ID를 보낸다. */
class CQuickSlot final
{
public:
	const string& Get_Skill(uint32_t iSlot) const { return m_strSkills[iSlot]; }
	void Set_Skill(uint32_t iSlot, const string& strSkillID);
	void Swap(uint32_t iSrc, uint32_t iDst);

	/* quickslot.json: { "<직업 이름>": ["upper_slash", "", ...] } */
	HRESULT Load(const tchar_t* pFilePath, const string& strJob);
	HRESULT Save(const tchar_t* pFilePath, const string& strJob) const;

private:
	string m_strSkills[QUICKSLOT_COUNT];
};

NS_END
