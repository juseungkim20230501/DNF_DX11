#pragma once

#include "Layer.h"

NS_BEGIN(Engine)

class CObject_Manager final
{
private:
	CObject_Manager();

public:
	~CObject_Manager();

public:
	shared_ptr<CComponent> Get_Component(uint32_t iLevelIndex, const wstring_t& strLayerTag, const wstring_t& strComponentTag, uint32_t iIndex);
	const list<shared_ptr<CGameObject>>& Get_GameObjects_in_Layer(uint32_t iLevelIndex, const wstring_t& strLayerTag);

public:
	HRESULT Initialize(uint32_t iNumLevels);
	HRESULT Add_GameObject_to_Layer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, void* pArg, shared_ptr<CGameObject>* ppOut = nullptr);
	HRESULT Remove_GameObject_from_Layer(uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, const shared_ptr<CGameObject>& pGameObject);
	void Priority_Update(f32_t fTimeDelta);
	void Update(f32_t fTimeDelta);
	void Late_Update(f32_t fTimeDelta);
	HRESULT Clear(uint32_t iClearLevelID);

private:
	uint32_t m_iNumLevels = {};

private:
	unique_ptr<map<const wstring_t, shared_ptr<CLayer>>[]> m_pLayers = { nullptr };
	typedef map<const wstring_t, shared_ptr<CLayer>> LAYERS;

private:
	CLayer* Find_Layer(uint32_t iLevelIndex, const wstring_t& strLayerTag);

public:
	static unique_ptr<CObject_Manager> Create(uint32_t iNumLevels);
};

NS_END