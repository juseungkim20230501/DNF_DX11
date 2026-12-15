#pragma once

#include "Client_Defines.h"
#include "Camera.h"

NS_BEGIN(Client)

class CActor;

/* 필드 레벨 카메라: 로컬 플레이어 x를 데드존 방식으로 따라간다 (Layer_Camera, 레벨마다 하나).
   Late_Update = 모든 오브젝트가 이번 프레임에 움직인 뒤 → 같은 프레임 위치를 따라가서 1프레임 늦게 따라오는 떨림이 없다 */
class CCamera_Player final : public CCamera
{
public:

private:
	CCamera_Player(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CCamera_Player(const CCamera_Player& Prototype);

public:
	virtual ~CCamera_Player();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Late_Update(f32_t fTimeDelta) override;

	/* 따라갈 대상 (로컬 플레이어). 정하는 순간 대상이 화면 가운데 오게 놓는다. 없으면 고정 */
	void Set_Target(const shared_ptr<CActor>& pTarget);

private:
	weak_ptr<CActor> m_pTarget;

public:
	static unique_ptr<CCamera_Player> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
