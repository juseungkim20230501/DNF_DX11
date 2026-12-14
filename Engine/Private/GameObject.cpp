#include "GameObject.h"

CGameObject::CGameObject(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CPrototype { pDevice, pContext }
{
}

CGameObject::~CGameObject()
{
	Free();
}

shared_ptr<CComponent> CGameObject::Get_Component(const wstring_t& strComponentTag)
{
	auto iter = m_Components.find(strComponentTag);

	if (iter == m_Components.end())
		return nullptr;

	return iter->second;
}

HRESULT CGameObject::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CGameObject::Initialize(void* pArg)
{
	if (pArg)
	{
		auto pDesc = static_cast<CGameObject::GAMEOBJECT_DESC*>(pArg);
	}

	m_pTransformCom = CTransform::Create(m_pDevice, m_pContext);

	if (!m_pTransformCom)
		return E_FAIL;

	if (FAILED(m_pTransformCom->Initialize(pArg)))
		return E_FAIL;

	return S_OK;
}

void CGameObject::Priority_Update(f32_t fTimeDelta)
{
}

void CGameObject::Update(f32_t fTimeDelta)
{
}

void CGameObject::Late_Update(f32_t fTimeDelta)
{
}

HRESULT CGameObject::Render()
{
	return S_OK;
}

CComponent* CGameObject::Find_Component(const wstring_t& strComponentTag)
{
	auto iter = m_Components.find(strComponentTag);

	if (iter == m_Components.end())
		return nullptr;

	return iter->second.get();
}

void CGameObject::Free()
{
	m_Components.clear();
}