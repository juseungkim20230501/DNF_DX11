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
	bool_t Has_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag);
	shared_ptr<CPrototype> Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg);
	HRESULT Clear(uint32_t iClearLevelID);

private:
	uint32_t m_iNumLevels = {};

private:
	unique_ptr<map<const wstring_t, unique_ptr<CPrototype>>[]> m_pPrototypes = { nullptr };

	/* 로더 스레드가 Add_Prototype을 하는 동안 메인 스레드가 Clone_Prototype을 할 수 있다 (게임 도중 객체 생성).
	   map 찾기·넣기·지우기만 잠근다. 찾은 원본의 Clone은 잠금 밖에서 한다:
	   Clone 안에서 다시 Clone_Prototype을 부르므로(컴포넌트 붙이기) 잠근 채로 부르면 같은 스레드가 다시 잠그게 된다.
	   std::map은 다른 원소를 넣어도 기존 원소 주소가 바뀌지 않고, 지우기(Clear)는 레벨을 바꿀 때 메인 스레드에서만 한다 */
	shared_mutex m_Mutex;
	typedef map<const wstring_t, unique_ptr<CPrototype>> PROTOTYPES;

private:
	CPrototype* Find_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag);

public:
	static unique_ptr<CPrototype_Manager> Create(uint32_t iNumLevels);
};

NS_END