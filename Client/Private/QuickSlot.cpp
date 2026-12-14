#include "QuickSlot.h"

#include <fstream>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

void CQuickSlot::Set_Skill(uint32_t iSlot, const string& strSkillID)
{
	if (iSlot >= QUICKSLOT_COUNT)
		return;

	/* 같은 스킬은 한 슬롯에만: 다른 슬롯에 있던 건 비운다 */
	if (!strSkillID.empty())
	{
		for (auto& strSkill : m_strSkills)
		{
			if (strSkill == strSkillID)
				strSkill.clear();
		}
	}

	m_strSkills[iSlot] = strSkillID;
}

void CQuickSlot::Swap(uint32_t iSrc, uint32_t iDst)
{
	if (iSrc >= QUICKSLOT_COUNT || iDst >= QUICKSLOT_COUNT)
		return;

	swap(m_strSkills[iSrc], m_strSkills[iDst]);
}

HRESULT CQuickSlot::Load(const tchar_t* pFilePath, const string& strJob)
{
	ifstream File(pFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded() || !Json.contains(strJob) || !Json[strJob].is_array())
		return E_FAIL;

	const nlohmann::json& Slots = Json[strJob];
	for (uint32_t i = 0; i < QUICKSLOT_COUNT; ++i)
		m_strSkills[i] = (i < Slots.size() && Slots[i].is_string()) ? Slots[i].get<string>() : string();

	return S_OK;
}

HRESULT CQuickSlot::Save(const tchar_t* pFilePath, const string& strJob) const
{
	/* 다른 직업 배치는 유지하고 내 직업 항목만 덮어쓴다 */
	nlohmann::json Json = nlohmann::json::object();
	{
		ifstream File(pFilePath);
		if (File.is_open())
		{
			nlohmann::json Old = nlohmann::json::parse(File, nullptr, false);
			if (!Old.is_discarded() && Old.is_object())
				Json = move(Old);
		}
	}

	Json[strJob] = nlohmann::json::array();
	for (auto& strSkill : m_strSkills)
		Json[strJob].push_back(strSkill);

	ofstream File(pFilePath);
	if (!File.is_open())
		return E_FAIL;

	File << Json.dump(2);

	return S_OK;
}
