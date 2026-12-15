#pragma once

#include "GameObject.h"
#include "SpriteSheet.h"
#include "BitmapFont.h"

NS_BEGIN(Engine)

/* 화면에 고정된 UI의 공통 부모.
   - 좌표 = UI 픽셀: 보이는 화면 왼쪽 위 (0, 0), 오른쪽 아래 (Get_ViewSize). 픽셀 화면(1배 렌더 타깃)이 켜져 있으면 그 픽셀.
     SpriteBatch가 UI 그룹을 단위 뷰로 그리므로 카메라와 무관하다
   - 보이기/숨기기 + 나타날 때 페이드, 마우스(창 좌표 → UI 픽셀, 누름/뗌 순간), 그리기 도우미(프레임·사각형·테두리)
   - 월드 행렬·셰이더는 쓰지 않는다: 그리기는 전부 CSpriteSheet → SpriteBatch(UI 그룹) */
class ENGINE_DLL CUIObject abstract : public CGameObject
{
public:
	typedef struct tagUIObjectDesc : public CGameObject::GAMEOBJECT_DESC
	{
		f32_t fX = {}, fY = {};				/* 왼쪽 위 (UI 픽셀) */
		f32_t fSizeX = {}, fSizeY = {};
		bool_t isVisible = { true };
		f32_t fFadeTime = { 0.15f };		/* 보이기 시작할 때 투명 → 불투명에 걸리는 시간 (0 = 바로) */
	} UIOBJECT_DESC;

protected:
	CUIObject(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CUIObject(const CUIObject& Prototype);

public:
	virtual ~CUIObject();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	/* 자식은 Update 앞에서 __super::Update를 부른다 (페이드·마우스 갱신) */
	virtual void Update(f32_t fTimeDelta) override;
	virtual void Late_Update(f32_t fTimeDelta) override;

public:
	void Set_Rect(f32_t fX, f32_t fY, f32_t fSizeX, f32_t fSizeY);
	float4_t Get_Rect() const { return float4_t(m_fX, m_fY, m_fX + m_fSizeX, m_fY + m_fSizeY); }
	/* 숨김 → 보임이면 페이드를 처음부터 */
	void Set_Visible(bool_t isVisible);
	bool_t Is_Visible() const { return m_isVisible; }

protected:
	f32_t m_fX = {}, m_fY = {}, m_fSizeX = {}, m_fSizeY = {};
	bool_t m_isVisible = { true };
	f32_t m_fFadeTime = { 0.15f };
	f32_t m_fVisibleTime = {};			/* 보이기 시작한 뒤 시간 */
	f32_t m_fAlpha = { 1.f };			/* 페이드 알파. 그리기 도우미가 색에 곱한다 */

	/* 마우스 (입력 장치 값을 Update에서 UI 픽셀로 바꿔 둔다. 디버그 도구가 마우스를 잡고 있으면 입력 장치가 비워서 준다) */
	float2_t m_vMouse = {};				/* UI 픽셀 */
	bool_t m_isMouseDown = { false };	/* 왼쪽 버튼 누르는 중 */
	bool_t m_isClickBlocked = { false };	/* 열릴 때 이미 눌려 있던 버튼: 뗄 때까지 클릭으로 치지 않음 */

	shared_ptr<CSpriteSheet> m_pSolidCom = { nullptr };	/* 4x4 흰색 (Draw_Rect) */

protected:
	/* 보이는 화면 크기 = 투영 행렬 (직교: _11 = 2 / 폭, _22 = -2 / 높이) */
	float2_t Get_ViewSize() const;

	/* 왼쪽 버튼 이번 프레임에 눌림 / 뗌 */
	bool_t Is_MousePressed() const;
	bool_t Is_MouseReleased() const;
	bool_t Is_MouseOver(const float4_t& vRect) const { return Contains(vRect, m_vMouse); }
	/* 열린 순간 눌려 있던 버튼을 클릭으로 치지 않게 */
	void Ignore_CurrentClick();

	/* 그리기 (UI 그룹, 색 알파에 m_fAlpha를 곱한다) */
	/* 캔버스 왼쪽 위를 (x, y)에 놓는다 → 프레임은 캔버스 오프셋 자리 (원본 화면 배치를 그대로 쓰는 UI) */
	void Draw_Canvas(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY, float4_t vColor = { 1.f, 1.f, 1.f, 1.f }) const;
	/* 프레임 왼쪽 위를 (x, y)에 놓는다 (캔버스 오프셋 무시) */
	void Draw_Frame(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY, float4_t vColor = { 1.f, 1.f, 1.f, 1.f }) const;
	/* Draw_Frame과 같은 자리에 일부만 (vCrop = 왼, 위, 오른, 아래 비율). 게이지 */
	void Draw_FrameCrop(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY, const float4_t& vCrop, float4_t vColor = { 1.f, 1.f, 1.f, 1.f }) const;
	void Draw_Rect(const float4_t& vRect, float4_t vColor) const;
	void Draw_Border(const float4_t& vRect, f32_t fThickness, float4_t vColor) const;
	/* 프레임을 사각형 크기로 늘려 그린다 (막대·창 가운데) */
	void Draw_Stretch(const CSpriteSheet& Sheet, uint32_t iFrame, const float4_t& vRect, float4_t vColor = { 1.f, 1.f, 1.f, 1.f }) const;
	/* 9조각 창: iFirstFrame부터 9장 = 왼쪽 위, 위, 오른쪽 위, 왼쪽, 가운데, 오른쪽, 왼쪽 아래, 아래, 오른쪽 아래.
	   모서리는 원래 크기, 변은 한 방향으로, 가운데는 양쪽으로 늘린다 → 어떤 크기의 창이든 테두리 두께가 같다 */
	void Draw_NineSlice(const CSpriteSheet& Sheet, uint32_t iFirstFrame, const float4_t& vRect, float4_t vColor = { 1.f, 1.f, 1.f, 1.f }) const;
	void Draw_Text(const CBitmapFont& Font, const string& strText, f32_t fX, f32_t fY, float4_t vColor = { 1.f, 1.f, 1.f, 1.f },
		CBitmapFont::ALIGN eAlign = CBitmapFont::ALIGN::LEFT) const;

	static float2_t Get_FrameSize(const CSpriteSheet& Sheet, uint32_t iFrame);
	/* 캔버스 기준 프레임 영역을 (x, y)만큼 옮긴 사각형 (Draw_Canvas로 그린 자리) */
	static float4_t Get_CanvasRect(const CSpriteSheet& Sheet, uint32_t iFrame, f32_t fX, f32_t fY);
	static bool_t Contains(const float4_t& vRect, const float2_t& vPoint)
	{
		return vPoint.x >= vRect.x && vPoint.x < vRect.z && vPoint.y >= vRect.y && vPoint.y < vRect.w;
	}

private:
	void Update_Mouse();

public:
	virtual shared_ptr<CPrototype> Clone(void* pArg) PURE;
};

NS_END
