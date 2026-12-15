#include "SpriteSheet.h"

#include "GameInstance.h"

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

CSpriteSheet::CSpriteSheet(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CComponent { pDevice, pContext }
{
}

CSpriteSheet::~CSpriteSheet()
{
}

HRESULT CSpriteSheet::Initialize_Prototype(const tchar_t* pAtlasFilePath, const tchar_t* pFrameFilePath)
{
	if (FAILED(CreateWICTextureFromFile(m_pDevice.Get(), pAtlasFilePath, nullptr, &m_pSRV)))
		return E_FAIL;

	ifstream File(pFrameFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return E_FAIL;

	const f32_t fAtlasW = Json["atlasW"].get<f32_t>();
	const f32_t fAtlasH = Json["atlasH"].get<f32_t>();

	m_Frames.reserve(Json["frames"].size());

	for (auto& Frame : Json["frames"])
	{
		SPRITE_FRAME Desc{};
		Desc.vUVOffset = float2_t(Frame["x"].get<f32_t>() / fAtlasW, Frame["y"].get<f32_t>() / fAtlasH);
		Desc.vUVScale = float2_t(Frame["w"].get<f32_t>() / fAtlasW, Frame["h"].get<f32_t>() / fAtlasH);
		Desc.vSize = float2_t(Frame["w"].get<f32_t>(), Frame["h"].get<f32_t>());
		Desc.vOffset = float2_t(Frame["ox"].get<f32_t>(), Frame["oy"].get<f32_t>());

		m_Frames.push_back(Desc);
	}

	return S_OK;
}

HRESULT CSpriteSheet::Initialize_Prototype_Solid()
{
	constexpr uint32_t SOLID_SIZE = 4;
	uint32_t Pixels[SOLID_SIZE * SOLID_SIZE];
	fill(begin(Pixels), end(Pixels), 0xFFFFFFFFu);

	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = TextureDesc.Height = SOLID_SIZE;
	TextureDesc.MipLevels = TextureDesc.ArraySize = 1;
	TextureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	TextureDesc.SampleDesc.Count = 1;
	TextureDesc.Usage = D3D11_USAGE_IMMUTABLE;
	TextureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	D3D11_SUBRESOURCE_DATA InitialData{};
	InitialData.pSysMem = Pixels;
	InitialData.SysMemPitch = SOLID_SIZE * sizeof(uint32_t);

	ComPtr<ID3D11Texture2D> pTexture = { nullptr };
	if (FAILED(m_pDevice->CreateTexture2D(&TextureDesc, &InitialData, &pTexture)))
		return E_FAIL;
	if (FAILED(m_pDevice->CreateShaderResourceView(pTexture.Get(), nullptr, &m_pSRV)))
		return E_FAIL;

	SPRITE_FRAME Desc{};
	Desc.vUVOffset = float2_t(0.f, 0.f);
	Desc.vUVScale = float2_t(1.f, 1.f);
	Desc.vSize = float2_t(static_cast<f32_t>(SOLID_SIZE), static_cast<f32_t>(SOLID_SIZE));
	Desc.vOffset = float2_t(0.f, 0.f);
	m_Frames.push_back(Desc);

	return S_OK;
}

HRESULT CSpriteSheet::Initialize(void* pArg)
{
	return S_OK;
}

const CSpriteSheet::SPRITE_FRAME* CSpriteSheet::Get_Frame(uint32_t iFrameIndex) const
{
	if (iFrameIndex >= m_Frames.size())
		return nullptr;

	return &m_Frames[iFrameIndex];
}

void CSpriteSheet::Draw(const DRAW_DESC& DrawDesc) const
{
	const SPRITE_FRAME* pFrame = Get_Frame(DrawDesc.iFrame);

	/* 무기 레이어 등은 프레임에 따라 비어 있을 수 있다 */
	if (!pFrame || pFrame->vSize.x <= 0.f)
		return;

	/* 발밑 기준 로컬 사각형: 프레임 좌상단 = 오프셋 - 기준점. fExpand만큼 사방으로 넓힌다 (외곽선) */
	const f32_t fExpand = DrawDesc.fExpand;
	const float4_t& C = DrawDesc.vCrop;
	if (C.z <= C.x || C.w <= C.y)
		return;
	f32_t fLeft = pFrame->vOffset.x - DrawDesc.vPivot.x - fExpand + pFrame->vSize.x * C.x;
	f32_t fRight = fLeft + pFrame->vSize.x * (C.z - C.x) + fExpand * 2.f;
	const f32_t fTop = pFrame->vOffset.y - DrawDesc.vPivot.y - fExpand + pFrame->vSize.y * C.y;
	const f32_t fBottom = fTop + pFrame->vSize.y * (C.w - C.y) + fExpand * 2.f;

	/* 왼쪽을 볼 때는 기준점(x = 0)을 축으로 뒤집고 UV도 좌우 반전 */
	const bool_t isFlipX = DrawDesc.fDir < 0.f;
	if (isFlipX)
	{
		const f32_t fTemp = fLeft;
		fLeft = -fRight;
		fRight = -fTemp;
	}

	const float2_t vLocal[4] = { { fLeft, fTop }, { fRight, fTop }, { fRight, fBottom }, { fLeft, fBottom } };
	const float4_t& M = DrawDesc.vTransform;

	SPRITE_DESC SpriteDesc{};
	SpriteDesc.pSRV = m_pSRV.Get();
	for (uint32_t i = 0; i < 4; ++i)
	{
		SpriteDesc.vPoints[i].x = DrawDesc.vFootPos.x + vLocal[i].x * M.x + vLocal[i].y * M.y;
		SpriteDesc.vPoints[i].y = DrawDesc.vFootPos.y + vLocal[i].x * M.z + vLocal[i].y * M.w;
	}
	/* 넓힌 만큼 UV도 넓힌다 (1px = UV 크기 / 픽셀 크기). 셰이더는 원래 범위(vUVRect) 밖을 투명으로 본다 */
	/* 잘라 그리면(vCrop) 원래 범위도 같이 줄인다 */
	const float2_t vUVStart = float2_t(pFrame->vUVOffset.x + pFrame->vUVScale.x * C.x, pFrame->vUVOffset.y + pFrame->vUVScale.y * C.y);
	const float2_t vUVSize = float2_t(pFrame->vUVScale.x * (C.z - C.x), pFrame->vUVScale.y * (C.w - C.y));
	const float2_t vUVPerPixel = float2_t(pFrame->vUVScale.x / pFrame->vSize.x, pFrame->vUVScale.y / pFrame->vSize.y);
	SpriteDesc.vUVOffset = float2_t(vUVStart.x - fExpand * vUVPerPixel.x, vUVStart.y - fExpand * vUVPerPixel.y);
	SpriteDesc.vUVScale = float2_t(vUVSize.x + fExpand * 2.f * vUVPerPixel.x, vUVSize.y + fExpand * 2.f * vUVPerPixel.y);
	SpriteDesc.vUVRect = float4_t(vUVStart.x, vUVStart.y, vUVStart.x + vUVSize.x, vUVStart.y + vUVSize.y);
	SpriteDesc.vColor = DrawDesc.vColor;
	SpriteDesc.isFlipX = isFlipX;
	SpriteDesc.eGroup = DrawDesc.eGroup;
	SpriteDesc.fSortY = DrawDesc.fSortY;
	SpriteDesc.ePass = DrawDesc.ePass;
	SpriteDesc.fExpand = DrawDesc.fExpand;

	CGameInstance::Get().Add_Sprite(SpriteDesc);
}

unique_ptr<CSpriteSheet> CSpriteSheet::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAtlasFilePath, const tchar_t* pFrameFilePath)
{
	auto pInstance = unique_ptr<CSpriteSheet>(new CSpriteSheet(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype(pAtlasFilePath, pFrameFilePath)))
	{
		MSG_BOX("Failed to Created: CSpriteSheet");
		return nullptr;
	}

	return pInstance;
}

unique_ptr<CSpriteSheet> CSpriteSheet::Create_Solid(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CSpriteSheet>(new CSpriteSheet(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype_Solid()))
	{
		MSG_BOX("Failed to Created : CSpriteSheet (Solid)");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CSpriteSheet::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CSpriteSheet>(new CSpriteSheet(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned: CSpriteSheet");
		return nullptr;
	}

	return pInstance;
}
