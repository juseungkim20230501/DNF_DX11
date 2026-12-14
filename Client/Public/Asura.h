#pragma once

#include "Player.h"

NS_BEGIN(Client)

/* 아수라(남귀검사 전직): 기본 아바타 + 아수라 안대를 구운 몸 + 도(katana). 평타 콤보·스킬·캔슬은 Resources/Data/asura_actions.json */
class CAsura final : public CPlayer
{
private:
	CAsura(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CAsura();

public:
	virtual const char* Get_JobName() const override { return "asura"; }

protected:
	virtual HRESULT Ready_Job_Components() override;

public:
	static unique_ptr<CAsura> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
