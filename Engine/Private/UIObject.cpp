#include "UIObject.h"

CUIObject::CUIObject(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CUIObject::CUIObject(const CUIObject& Prototype)
	: CGameObject { Prototype }
	, m_fX { Prototype.m_fX }, m_fY { Prototype.m_fY }
	, m_fSizeX { Prototype.m_fSizeX }, m_fSizeY { Prototype.m_fSizeY }
	, m_isVisible { Prototype.m_isVisible }
	, m_fFadeTime { Prototype.m_fFadeTime }
{
}

CUIObject::~CUIObject()
{
}

HRESULT CUIObject::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CUIObject::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (pArg)
	{
		const UIOBJECT_DESC* pDesc = static_cast<const UIOBJECT_DESC*>(pArg);
		Set_Rect(pDesc->fX, pDesc->fY, pDesc->fSizeX, pDesc->fSizeY);
		m_isVisible = pDesc->isVisible;
		m_fFadeTime = pDesc->fFadeTime;
	}

	/* 사본마다 하나 (4x4 텍스처라 부담 없음, 프로토타입 등록이 필요 없다) */
	m_pSolidCom = CSpriteSheet::Create_Solid(m_pDevice, m_pContext);
	if (!m_pSolidCom)
		return E_FAIL;

	return S_OK;
}

void CUIObject::Update(f32_t fTimeDelta)
{
	if (!m_isVisible)
		return;

	m_fVisibleTime += fTimeDelta;
	m_fAlpha = m_fFadeTime > 0.f ? min(m_fVisibleTime / m_fFadeTime, 1.f) : 1.f;

	Update_Mouse();
}

void CUIObject::Late_Update(f32_t fTimeDelta)
{
	if (m_isVisible)
		CGameInstance::Get().Add_RenderObject(RENDERGROUP::UI, static_pointer_cast<CGameObject>(shared_from_this()));
}

void CUIObject::Set_Rect(f32_t fX, f32_t fY, f32_t fSizeX, f32_t fSizeY)
{
	m_fX = fX;
	m_fY = fY;
	m_fSizeX = fSizeX;
	m_fSizeY = fSizeY;
}

void CUIObject::Set_Visible(bool_t isVisible)
{
	if (isVisible && !m_isVisible)
	{
		m_fVisibleTime = 0.f;
		m_fAlpha = m_fFadeTime > 0.f ? 0.f : 1.f;
	}

	m_isVisible = isVisible;
}

float2_t CUIObject::Get_ViewSize() const
{
	const float4x4_t* pProj = CGameInstance::Get().Get_Transform(D3DTS::PROJ);
	return float2_t(2.f / pProj->_11, fabsf(2.f / pProj->_22));
}

void CUIObject::Update_Mouse()
{
	CGameInstance& GameInstance = CGameInstance::Get();

	/* 창 클라이언트 좌표 → UI 픽셀: 창 크기와 보이는 화면 크기의 비율 */
	int32_t iClientW = {}, iClientH = {};
	GameInstance.Get_ClientSize(iClientW, iClientH);
	const float2_t vCursor = GameInstance.Get_MousePos();
	if (iClientW <= 0 || iClientH <= 0 || vCursor.x < 0.f || vCursor.y < 0.f)
		m_vMouse = float2_t(-1.f, -1.f);
	else
	{
		const float2_t vView = Get_ViewSize();
		m_vMouse = float2_t(vCursor.x * vView.x / static_cast<f32_t>(iClientW), vCursor.y * vView.y / static_cast<f32_t>(iClientH));
	}

	m_isMouseDown = GameInstance.Mouse_Pressing(DIM::LB);

	/* 막아 둔 클릭은 버튼을 뗀 다음 프레임부터 풀린다 (뗀 프레임의 "뗌"도 무시) */
	if (m_isClickBlocked && !m_isMouseDown && !GameInstance.Mouse_Up(DIM::LB))
		m_isClickBlocked = false;
}

bool_t CUIObject::Is_MousePressed() const
{
	return !m_isClickBlocked && CGameInstance::Get().Mouse_Down(DIM::LB);
}

bool_t CUIObject::Is_MouseReleased() const
{
	return !m_isClickBlocked && CGameInstance::Get().Mouse_Up(DIM::LB);
}

void CUIObject::Ignore_CurrentClick()
{
	m_isClickBlocked = CGameInstance::Get().Mouse_Pressing(DIM::LB);
}

float2_t CUIObject::Get_FrameSize(const CSpriteSheet& Sheet, uint32_t iFrame)
{
	const CSpriteSheet::SPRITE_FRAME* pFrame = Sheet.Get_Frame(iFrame);
	return pFrame ? pFrame->vSize : float2_t(0.f, 0.f);
}

float4_t CUIObject::Get_CanvasRect(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY)
{
	const CSpriteSheet::SPRITE_FRAME* pFrame = Sheet.Get_Frame(iFrame);
	if (!pFrame)
		return float4_t(0.f, 0.f, 0.f, 0.f);

	const f32_t fLeft = fX + pFrame->vOffset.x, fTop = fY + pFrame->vOffset.y;
	return float4_t(fLeft, fTop, fLeft + pFrame->vSize.x, fTop + pFrame->vSize.y);
}

void CUIObject::Draw_Canvas(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY, float4_t vColor) const
{
	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.iFrame = iFrame;
	DrawDesc.vFootPos = float2_t(roundf(fX), roundf(fY));	/* 기준점 (0, 0) = 캔버스 왼쪽 위 */
	DrawDesc.vColor = float4_t(vColor.x, vColor.y, vColor.z, vColor.w * m_fAlpha);
	DrawDesc.eGroup = RENDERGROUP::UI;
	Sheet.Draw(DrawDesc);
}

void CUIObject::Draw_Frame(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY, float4_t vColor) const
{
	const CSpriteSheet::SPRITE_FRAME* pFrame = Sheet.Get_Frame(iFrame);
	if (!pFrame)
		return;

	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.iFrame = iFrame;
	DrawDesc.vFootPos = float2_t(roundf(fX), roundf(fY));
	DrawDesc.vPivot = pFrame->vOffset;		/* 캔버스 오프셋을 상쇄 → 프레임 왼쪽 위가 (x, y) */
	DrawDesc.vColor = float4_t(vColor.x, vColor.y, vColor.z, vColor.w * m_fAlpha);
	DrawDesc.eGroup = RENDERGROUP::UI;
	Sheet.Draw(DrawDesc);
}

void CUIObject::Draw_Rect(const float4_t& vRect, float4_t vColor) const
{
	if (!m_pSolidCom)
		return;

	/* 4x4 흰색 프레임을 사각형 크기로 늘린다 (2x2 변환의 대각 성분 = 배율) */
	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.vFootPos = float2_t(vRect.x, vRect.y);
	DrawDesc.vTransform = float4_t((vRect.z - vRect.x) / 4.f, 0.f, 0.f, (vRect.w - vRect.y) / 4.f);
	DrawDesc.vColor = float4_t(vColor.x, vColor.y, vColor.z, vColor.w * m_fAlpha);
	DrawDesc.eGroup = RENDERGROUP::UI;
	m_pSolidCom->Draw(DrawDesc);
}

void CUIObject::Draw_Border(const float4_t& vRect, f32_t fThickness, float4_t vColor) const
{
	const f32_t t = fThickness;
	Draw_Rect(float4_t(vRect.x, vRect.y, vRect.z, vRect.y + t), vColor);
	Draw_Rect(float4_t(vRect.x, vRect.w - t, vRect.z, vRect.w), vColor);
	Draw_Rect(float4_t(vRect.x, vRect.y + t, vRect.x + t, vRect.w - t), vColor);
	Draw_Rect(float4_t(vRect.z - t, vRect.y + t, vRect.z, vRect.w - t), vColor);
}
