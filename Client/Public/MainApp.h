#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

class CMainApp final
{
private:
	CMainApp();

public:
	~CMainApp();

public:
	HRESULT Initiailize();
	void Update(f32_t fTimeDelta);
	HRESULT Render();

private:
	ComPtr<ID3D11Device> m_pDevice = { nullptr };
	ComPtr<ID3D11DeviceContext> m_pContext = { nullptr };

private:
#ifdef USE_IMGUI
	HRESULT Ready_ImGui();		/* 개발 빌드만 (Debug에 USE_IMGUI 정의) */
#endif
	HRESULT Start_Level(LEVEL eStartLevelID);

public:
	static unique_ptr<CMainApp> Create();
	void Free();
};

NS_END
