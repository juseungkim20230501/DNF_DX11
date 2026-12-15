#include "Camera.h"

#include "GameInstance.h"

CCamera::CCamera(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CCamera::CCamera(const CCamera& Prototype)
	: CGameObject { Prototype }
	, m_tCamera { Prototype.m_tCamera }
{
}

CCamera::~CCamera()
{
}

HRESULT CCamera::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CCamera::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (pArg)
	{
		auto pDesc = static_cast<CAMERA_DESC*>(pArg);
		m_tCamera.fScreenWidth = pDesc->vScreenSize.x;
		m_tCamera.fScreenHeight = pDesc->vScreenSize.y;
		m_tCamera.fZoom = pDesc->fZoom;
		m_tCamera.fMapLeft = pDesc->fMapLeft;
		m_tCamera.fMapRight = pDesc->fMapRight;
	}

	m_tCamera.Clamp();
	Update_PipeLine();

	return S_OK;
}

void CCamera::Snap(f32_t fTargetX)
{
	m_tCamera.Snap(fTargetX);
	Update_PipeLine();
}

void CCamera::Update_PipeLine()
{
	CGameInstance& GameInstance = CGameInstance::Get();

	const f32_t fViewWidth = m_tCamera.Get_ViewWidth(), fViewHeight = m_tCamera.Get_ViewHeight();
	GameInstance.Set_PixelScreen(static_cast<uint32_t>(fViewWidth), static_cast<uint32_t>(fViewHeight));

	/* 2D 월드: 좌상단 (0, 0), 오른쪽 +x, 아래쪽 +y (월드 픽셀) */
	const float2_t vPos = m_tCamera.Get_SnappedPos();
	GameInstance.Set_Transform(D3DTS::VIEW, XMMatrixTranslation(-vPos.x, -vPos.y, 0.f));
	GameInstance.Set_Transform(D3DTS::PROJ, XMMatrixOrthographicOffCenterLH(0.f, fViewWidth, fViewHeight, 0.f, 0.f, 1.f));
}
