#include "Camera_Player.h"

#include "GameInstance.h"
#include "Actor.h"

CCamera_Player::CCamera_Player(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CCamera { pDevice, pContext }
{
}

CCamera_Player::CCamera_Player(const CCamera_Player& Prototype)
	: CCamera { Prototype }
{
}

CCamera_Player::~CCamera_Player()
{
}

HRESULT CCamera_Player::Initialize_Prototype()
{
	return __super::Initialize_Prototype();
}

HRESULT CCamera_Player::Initialize(void* pArg)
{
	return __super::Initialize(pArg);
}

void CCamera_Player::Set_Target(const shared_ptr<CActor>& pTarget)
{
	m_pTarget = pTarget;
	if (pTarget)
		Snap(pTarget->Get_Position().x);
}

void CCamera_Player::Late_Update(f32_t fTimeDelta)
{
	if (auto pTarget = m_pTarget.lock())
		m_tCamera.Follow(pTarget->Get_Position().x);

	m_tCamera.Update_Shake(fTimeDelta);
	Update_PipeLine();
}

unique_ptr<CCamera_Player> CCamera_Player::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CCamera_Player>(new CCamera_Player(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CCamera_Player");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CCamera_Player::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CCamera_Player>(new CCamera_Player(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CCamera_Player");
		return nullptr;
	}

	return pInstance;
}
