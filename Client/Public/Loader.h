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

	/* STATIC 리소스를 이미 읽었나. 로더 스레드만 읽고 쓴다.
	   로더는 한 번에 하나만 돈다: 이전 로더는 소멸자(Free)에서 스레드가 끝날 때까지 기다리고, 다음 로더는 그 뒤에 만들어진다 */
	static inline bool_t s_isStaticReady = { false };

public:
	static unique_ptr<CLoader> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eNextLevelID);
	void Free();
};

NS_END
