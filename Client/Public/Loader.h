#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

#include <atomic>

NS_BEGIN(Client)

class CLoader final
{
private:
	CLoader(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	~CLoader();

public:
	HRESULT Initialize(LEVEL eNextLevelID);
	HRESULT Start_Loading();
	bool_t Finished() const { return m_isFinished.load(); }

#ifdef _DEBUG
public:
	void Print_Text();
#endif // DEBUG

private:
	ComPtr<ID3D11Device> m_pDevice = { nullptr };
	ComPtr<ID3D11DeviceContext> m_pContext = { nullptr };
	LEVEL m_eNextLevelID = { LEVEL::END };

private:
	HANDLE m_hThread = {};

	/* 로딩 스레드가 쓰고 메인 스레드가 읽는 문구 -> 임계 영역으로 보호 */
	CRITICAL_SECTION m_CriticalSection = {};
	tchar_t m_szLoadingText[MAX_PATH] = {};

	/* 로딩 스레드가 true로 바꾸고 메인 스레드가 매 프레임 확인 -> atomic */
	atomic<bool_t> m_isFinished = { false };

private:
	void Set_LoadingText(const tchar_t* pText);
	HRESULT Ready_For_Static();
	HRESULT Ready_For_Field(LEVEL eLevel);

	/* 시트 프로토타입 하나: strPath = 확장자 없는 경로 (.png = 아틀라스, .json = 프레임) */
	HRESULT Add_SpriteSheet(uint32_t iLevel, const wstring_t& strPrototypeTag, const wstring_t& strPath);
	/* 캐릭터 종류(직업·몬스터) 하나의 그림: 몸·무기 레이어 시트, 애니메이터, 이펙트 시트.
	   strName = 폴더·데이터 이름 (Resources/Sprites/<이름>/, Data/<이름>_effects.json)
	   strTagName = 프로토타입 이름에 들어갈 이름: Prototype_Component_SpriteSheet_<태그><레이어>, Prototype_Component_Animator_<태그>
	   (CAsura·CMonster가 같은 규칙으로 찾는다) */
	HRESULT Ready_Character(uint32_t iLevel, const string& strName, const wstring_t& strTagName, const vector<pair<wstring_t, wstring_t>>& Layers);

	/* STATIC 리소스를 이미 읽었나. 로더 스레드만 읽고 쓴다.
	   로더는 한 번에 하나만 돈다: 이전 로더는 소멸자(Free)에서 스레드가 끝날 때까지 기다리고, 다음 로더는 그 뒤에 만들어진다 */
	static inline bool_t s_isStaticReady = { false };

public:
	static unique_ptr<CLoader> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eNextLevelID);
	void Free();
};

NS_END
