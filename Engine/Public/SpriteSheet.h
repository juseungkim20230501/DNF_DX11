#pragma once

#include "Component.h"

NS_BEGIN(Engine)

/* 아틀라스 텍스처 한 장 + 프레임별 (아틀라스 안 위치, 원본 캔버스 오프셋). dnf_atlas.py 결과를 읽는다. */
class ENGINE_DLL CSpriteSheet final : public CComponent
{
public:
	typedef struct tagSpriteFrame
	{
		float2_t vUVOffset;		/* 아틀라스 안 시작 UV */
		float2_t vUVScale;		/* 아틀라스 안 UV 크기 */
		float2_t vSize;			/* 픽셀 크기 (빈 프레임은 0) */
		float2_t vOffset;		/* 원본 캔버스 기준 좌상단 위치 */
	} SPRITE_FRAME;

	typedef struct tagDrawDesc
	{
		uint32_t iFrame = {};
		float2_t vFootPos = {};			/* 화면에서 발밑 위치 */
		float2_t vPivot = {};			/* 원본 캔버스에서 발밑 위치 */
		f32_t fDir = { 1.f };			/* 1: 원본 방향, -1: 좌우 반전 */
		float4_t vTransform = { 1.f, 0.f, 0.f, 1.f };	/* 발밑 기준 2x2 변환 (x' = x*x + y*y, y' = x*z + y*w). 그림자용 */
		float4_t vColor = { 1.f, 1.f, 1.f, 1.f };
		RENDERGROUP eGroup = { RENDERGROUP::ACTOR };
		f32_t fSortY = {};
		SPRITE_PASS ePass = { SPRITE_PASS::NORMAL };
		f32_t fExpand = {};				/* 사각형을 사방으로 몇 px 넓혀 그릴지 (외곽선이 그려질 자리). UV도 같은 비율로 넓힌다 */
		float4_t vCrop = { 0.f, 0.f, 1.f, 1.f };	/* 프레임에서 그릴 부분 (왼, 위, 오른, 아래 비율 0~1). 게이지: 아래에서부터 채우기 등 */
	} DRAW_DESC;

private:
	CSpriteSheet(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CSpriteSheet();

public:
	virtual HRESULT Initialize_Prototype(const tchar_t* pAtlasFilePath, const tchar_t* pFrameFilePath);
	/* 파일 없이 4x4 흰색 프레임 하나 (UI 바탕·어둡게 덮기: 변환으로 늘리고 색을 곱해서 쓴다) */
	HRESULT Initialize_Prototype_Solid();
	virtual HRESULT Initialize(void* pArg) override;

public:
	uint32_t Get_NumFrames() const { return static_cast<uint32_t>(m_Frames.size()); }
	const SPRITE_FRAME* Get_Frame(uint32_t iFrameIndex) const;
	void Draw(const DRAW_DESC& DrawDesc) const;

private:
	ComPtr<ID3D11ShaderResourceView> m_pSRV = { nullptr };
	vector<SPRITE_FRAME> m_Frames;

public:
	static unique_ptr<CSpriteSheet> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAtlasFilePath, const tchar_t* pFrameFilePath);
	static unique_ptr<CSpriteSheet> Create_Solid(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
