#ifndef Engine_Struct_h__
#define Engine_Struct_h__

#include "Engine_Typedef.h"

namespace Engine
{
	typedef struct tagEngineDesc
	{
		HINSTANCE hInst = {};
		HWND hWnd = {};
		WINMODE eWinMode = { WINMODE::END };
		uint32_t iNumLevels = {};
		uint32_t iWinSizeX{}, iWinSizeY{};
	} ENGINE_DESC;

	typedef struct tagVertexPosition
	{
		XMFLOAT3 vPosition;

		static constexpr uint32_t		iNumElements = { 1 };
		static constexpr D3D11_INPUT_ELEMENT_DESC		Elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
	} VTXPOS;

	typedef struct tagVertexPositionTexCoord
	{
		XMFLOAT3 vPosition;
		XMFLOAT2 vTexcoord;

		static constexpr uint32_t iNumElements = { 2 };
		static constexpr D3D11_INPUT_ELEMENT_DESC Elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
	} VTXTEX;

	/* 스프라이트 배치용: 위치는 이미 화면(월드) 좌표, 정점마다 색(곱하기)을 가진다 */
	typedef struct tagVertexSprite
	{
		XMFLOAT3 vPosition;
		XMFLOAT2 vTexcoord;
		XMFLOAT4 vColor;
		XMFLOAT4 vUVRect;		/* 이 프레임의 아틀라스 UV 범위 (u0, v0, u1, v1). 넓혀 그릴 때 범위 밖(옆 프레임)을 투명으로 본다 */

		static constexpr uint32_t iNumElements = { 4 };
		static constexpr D3D11_INPUT_ELEMENT_DESC Elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
	} VTXSPRITE;

	/* 스프라이트 한 장 그리기 요청. 렌더러가 모아서 정렬한 뒤 텍스처가 같은 것끼리 한 번에 그린다 */
	typedef struct tagSpriteDesc
	{
		ID3D11ShaderResourceView* pSRV = { nullptr };
		float2_t vPoints[4] = {};			/* 화면 좌표 꼭짓점: 좌상, 우상, 우하, 좌하 */
		float2_t vUVOffset = {};
		float2_t vUVScale = {};
		float4_t vUVRect = { 0.f, 0.f, 1.f, 1.f };	/* 샘플링을 허용할 UV 범위 (u0, v0, u1, v1) = 프레임 원래 범위 */
		float4_t vColor = { 1.f, 1.f, 1.f, 1.f };
		bool_t isFlipX = { false };
		RENDERGROUP eGroup = { RENDERGROUP::ACTOR };
		f32_t fSortY = {};					/* ACTOR 그룹 정렬 키 = 바닥 깊이 y */
		SPRITE_PASS ePass = { SPRITE_PASS::NORMAL };
		f32_t fExpand = {};					/* 사방으로 넓혀 그린 px. OUTLINE pass에서는 이 값이 외곽선 두께로 셰이더에 넘어간다 */
	} SPRITE_DESC;
}

#endif // Engine_Struct_h__
