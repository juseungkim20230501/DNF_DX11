#include "Asura.h"

#include "GameInstance.h"

CAsura::CAsura(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CPlayer { pDevice, pContext }
{
}

CAsura::~CAsura()
{
}

HRESULT CAsura::Ready_Job_Components()
{
	/* 그리는 순서: 몸(아바타 합성) -> 무기 c(칼날 전체) -> 무기 b(손잡이·코등이).
	   무기 손잡이는 손가락 자리가 비어 있어서, 몸 위에 그려야 손이 감싸 쥔 모양이 된다 */
	m_iShadowLayer = static_cast<uint32_t>(m_SpriteComs.size());
	if (FAILED(__super::Add_SpriteLayer(ETOUI(LEVEL::STATIC), TEXT("Prototype_Component_SpriteSheet_Asura_Body"), TEXT("Com_Sprite_Body"))))
		return E_FAIL;

	if (FAILED(__super::Add_SpriteLayer(ETOUI(LEVEL::STATIC), TEXT("Prototype_Component_SpriteSheet_Asura_Weapon_C"), TEXT("Com_Sprite_WeaponBlade"))))
		return E_FAIL;

	if (FAILED(__super::Add_SpriteLayer(ETOUI(LEVEL::STATIC), TEXT("Prototype_Component_SpriteSheet_Asura_Weapon_B"), TEXT("Com_Sprite_WeaponGrip"))))
		return E_FAIL;

	if (FAILED(__super::Add_Animator(ETOUI(LEVEL::STATIC), TEXT("Prototype_Component_Animator_Asura"))))
		return E_FAIL;

	/* 피격 박스: 대기 프레임 기준 몸 폭 약 50, 머리끝까지 약 112 */
	m_tHurtBox = { 50.f, 20.f, 105.f, 0.f };

	/* 머리: 얼굴(안대) 가운데가 발보다 바라보는 쪽으로 약 8px, 머리끝은 걷기 프레임이 가장 높음 128 (body.png 실측) */
	m_tHead = { 8.f, 128.f };

	return S_OK;
}

unique_ptr<CAsura> CAsura::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CAsura>(new CAsura(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CAsura");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CAsura::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CAsura>(new CAsura(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CAsura");
		return nullptr;
	}

	return pInstance;
}
