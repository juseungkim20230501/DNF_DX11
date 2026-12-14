#pragma once

#include "Client_Defines.h"
#include "Level.h"

NS_BEGIN(Client)

class CLevel_Loading final : public CLevel
{
private:
	CLevel_Loading(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CLevel_Loading();

public:
	virtual HRESULT Initialize(LEVEL eNextLevelID, LEVEL ePrevLevelID);
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

private:
	LEVEL m_eNextLevelID = { LEVEL::END };
	LEVEL m_ePrevLevelID = { LEVEL::END };	/* 어디서 왔나 → 다음 필드 레벨의 시작 위치 */
	unique_ptr<class CLoader> m_pLoader = { nullptr };

public:
	static unique_ptr<CLevel_Loading> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eNextLevelID, LEVEL ePrevLevelID = LEVEL::END);
};

NS_END
