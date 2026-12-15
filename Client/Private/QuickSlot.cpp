#include "QuickSlot.h"


#include "JsonUtil.h"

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
	json_t Json;
	if (!Json_Load(pFilePath, Json, false) || !Json.contains(strJob) || !Json[strJob].is_array())
		return E_FAIL;

	const json_t& Slots = Json[strJob];
	for (uint32_t i = 0; i < QUICKSLOT_COUNT; ++i)
		m_strSkills[i] = (i < Slots.size() && Slots[i].is_string()) ? Slots[i].get<string>() : string();

	return S_OK;
}

HRESULT CQuickSlot::Save(const tchar_t* pFilePath, const string& strJob) const
{
	/* 다른 직업 배치는 유지하고 내 직업 항목만 덮어쓴다 */
	json_t Json = json_t::object();
	Json_Load(pFilePath, Json);		/* 없거나 깨졌으면 빈 객체에서 시작 */

	Json[strJob] = json_t::array();
	for (auto& strSkill : m_strSkills)
		Json[strJob].push_back(strSkill);

	return Json_Save(pFilePath, Json, 2);
}
