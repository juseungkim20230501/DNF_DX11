#include "ScreenFade.h"

CScreenFade::CScreenFade(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CScreenFade::CScreenFade(const CScreenFade& Prototype)
	: CUIObject { Prototype }
{
}

CScreenFade::~CScreenFade()
{
}

HRESULT CScreenFade::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	return S_OK;
}

HRESULT CScreenFade::Initialize(void* pArg)
{
	UIOBJECT_DESC Desc{};
	Desc.isVisible = true;
	Desc.fFadeTime = 0.f;		/* CUIObject의 "나타날 때 페이드"는 안 씀 (어둡기를 직접 정함) */
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	return S_OK;
}

void CScreenFade::Update(f32_t fTimeDelta)
{
	__super::Update(fTimeDelta);

	if (m_fDarkness < m_fTarget)
		m_fDarkness = min(m_fDarkness + m_fSpeed * fTimeDelta, m_fTarget);
	else if (m_fDarkness > m_fTarget)
		m_fDarkness = max(m_fDarkness - m_fSpeed * fTimeDelta, m_fTarget);
}

HRESULT CScreenFade::Render()
{
	if (m_fDarkness <= 0.f)
		return S_OK;

	const float2_t vView = Get_ViewSize();
	Draw_Rect(float4_t(0.f, 0.f, vView.x, vView.y), float4_t(0.f, 0.f, 0.f, m_fDarkness));
	return S_OK;
}

void CScreenFade::Start(f32_t fTarget, f32_t fTime)
{
	/* 속도 = 끝에서 끝(0 ↔ 1)까지 fTime. 중간에서 시작하면 남은 만큼만 걸린다 */
	m_fTarget = fTarget;
	m_fSpeed = fTime > 0.f ? 1.f / fTime : FLT_MAX;
}

unique_ptr<CScreenFade> CScreenFade::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CScreenFade>(new CScreenFade(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CScreenFade");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CScreenFade::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CScreenFade>(new CScreenFade(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CScreenFade");
		return nullptr;
	}

	return pInstance;
}
