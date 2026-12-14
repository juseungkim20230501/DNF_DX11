#pragma once

#include "Shader.h"
#include "Texture.h"
#include "Transform.h"
#include "VIBuffer_Rect.h"
#include "SpriteSheet.h"
#include "Animator.h"

NS_BEGIN(Engine)

class CPrototype_Manager final
{
private:
	CPrototype_Manager();

public:
	~CPrototype_Manager();

public:
	HRESULT Initialize(uint32_t iNumLevels);
	HRESULT Add_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, unique_ptr<CPrototype> pPrototype);
	shared_ptr<CPrototype> Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg);
	HRESULT Clear(uint32_t iClearLevelID);

private:
	uint32_t m_iNumLevels = {};

private:
	unique_ptr<map<const wstring_t, unique_ptr<CPrototype>>[]> m_pPrototypes = { nullptr };
	typedef map<const wstring_t, unique_ptr<CPrototype>> PROTOTYPES;

private:
	CPrototype* Find_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag);

public:
	static unique_ptr<CPrototype_Manager> Create(uint32_t iNumLevels);
};

NS_END