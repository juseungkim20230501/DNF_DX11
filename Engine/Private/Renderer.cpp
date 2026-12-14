#include "Renderer.h"

#include "GameInstance.h"
#include "SpriteBatch.h"
#include "Shader.h"

CRenderer::CRenderer(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: m_pDevice { pDevice }
	, m_pContext { pContext }
{
}

CRenderer::~CRenderer()
{
}

HRESULT CRenderer::Initialize()
{
	m_pSpriteBatch = CSpriteBatch::Create(m_pDevice, m_pContext);
	if (!m_pSpriteBatch)
		return E_FAIL;

	if (FAILED(Ready_Upscale()))
		return E_FAIL;

	return S_OK;
}

HRESULT CRenderer::Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<CGameObject> pRenderObject)
{
	if (!pRenderObject ||
		eRenderGroupID < RENDERGROUP::BACKGROUND ||
		eRenderGroupID >= RENDERGROUP::END)
		return E_FAIL;

	m_RenderObjects[ETOUI(eRenderGroupID)].push_back(pRenderObject);

	return S_OK;
}

HRESULT CRenderer::Draw()
{
	if (!m_pPixelRTV)
		return Draw_World();

	/* 픽셀 화면: 지금 출력(백 버퍼)과 뷰포트를 기억해 두고, 1배 렌더 타깃에 그린 뒤 되돌려서 확대한다 */
	ComPtr<ID3D11RenderTargetView> pBackBufferRTV = { nullptr };
	ComPtr<ID3D11DepthStencilView> pDSV = { nullptr };
	m_pContext->OMGetRenderTargets(1, &pBackBufferRTV, &pDSV);

	uint32_t iNumViewports = 1;
	D3D11_VIEWPORT BackBufferViewport{};
	m_pContext->RSGetViewports(&iNumViewports, &BackBufferViewport);

	ID3D11RenderTargetView* pPixelRTV = m_pPixelRTV.Get();
	m_pContext->OMSetRenderTargets(1, &pPixelRTV, nullptr);

	D3D11_VIEWPORT PixelViewport{};
	PixelViewport.Width = static_cast<f32_t>(m_iPixelWidth);
	PixelViewport.Height = static_cast<f32_t>(m_iPixelHeight);
	PixelViewport.MaxDepth = 1.f;
	m_pContext->RSSetViewports(1, &PixelViewport);

	const f32_t vClear[4] = { 0.f, 0.f, 0.f, 1.f };
	m_pContext->ClearRenderTargetView(pPixelRTV, vClear);

	const HRESULT hr = Draw_World();

	if (FAILED(Upscale(pBackBufferRTV.Get(), pDSV.Get(), BackBufferViewport)))
		return E_FAIL;

	return hr;
}

HRESULT CRenderer::Draw_World()
{
	/* 1) 오브젝트 Render(): 스프라이트 요청만 모은다 (캐릭터가 그림자 그룹에도 요청할 수 있으므로 전부 먼저 모음)
	   2) 배치: 그룹 순서대로, ACTOR는 깊이 정렬 후 텍스처가 같은 것끼리 묶어서 그린다 */
	for (uint32_t i = 0; i < ETOUI(RENDERGROUP::END); ++i)
	{
		if (FAILED(Render_Group(static_cast<RENDERGROUP>(i))))
			return E_FAIL;
	}

	if (FAILED(m_pSpriteBatch->Flush()))
		return E_FAIL;

#ifdef _DEBUG
	if (FAILED(Render_Debug()))
		return E_FAIL;
#endif

	return S_OK;
}

HRESULT CRenderer::Set_PixelScreen(uint32_t iWidth, uint32_t iHeight)
{
	if (iWidth == m_iPixelWidth && iHeight == m_iPixelHeight)
		return S_OK;

	m_pPixelSRV.Reset();
	m_pPixelRTV.Reset();
	m_pPixelTexture.Reset();
	m_iPixelWidth = m_iPixelHeight = 0;

	if (0 == iWidth || 0 == iHeight)
		return S_OK;

	D3D11_TEXTURE2D_DESC TextureDesc{};
	TextureDesc.Width = iWidth;
	TextureDesc.Height = iHeight;
	TextureDesc.MipLevels = 1;
	TextureDesc.ArraySize = 1;
	TextureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	TextureDesc.SampleDesc.Count = 1;
	TextureDesc.Usage = D3D11_USAGE_DEFAULT;
	TextureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	if (FAILED(m_pDevice->CreateTexture2D(&TextureDesc, nullptr, &m_pPixelTexture)) ||
		FAILED(m_pDevice->CreateRenderTargetView(m_pPixelTexture.Get(), nullptr, &m_pPixelRTV)) ||
		FAILED(m_pDevice->CreateShaderResourceView(m_pPixelTexture.Get(), nullptr, &m_pPixelSRV)))
	{
		m_pPixelSRV.Reset();
		m_pPixelRTV.Reset();
		m_pPixelTexture.Reset();
		return E_FAIL;
	}

	m_iPixelWidth = iWidth;
	m_iPixelHeight = iHeight;

	return S_OK;
}

HRESULT CRenderer::Ready_Upscale()
{
	/* 화면 전체를 덮는 삼각형 하나 (클립 좌표). 사각형 두 개보다 대각선 이음매가 없다 */
	const float2_t vVertices[3] = { { -1.f, -1.f }, { -1.f, 3.f }, { 3.f, -1.f } };

	D3D11_BUFFER_DESC BufferDesc{};
	BufferDesc.ByteWidth = sizeof(vVertices);
	BufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
	BufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

	D3D11_SUBRESOURCE_DATA InitialData{};
	InitialData.pSysMem = vVertices;

	if (FAILED(m_pDevice->CreateBuffer(&BufferDesc, &InitialData, &m_pFullScreenVB)))
		return E_FAIL;

	static const D3D11_INPUT_ELEMENT_DESC Elements[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};

	m_pUpscaleShader = CShader::Create(m_pDevice, m_pContext, TEXT("../ShaderFiles/Shader_Upscale.hlsl"), Elements, 1);
	if (!m_pUpscaleShader)
		return E_FAIL;

	return S_OK;
}

HRESULT CRenderer::Upscale(ID3D11RenderTargetView* pBackBufferRTV, ID3D11DepthStencilView* pDSV, const D3D11_VIEWPORT& BackBufferViewport)
{
	m_pContext->OMSetRenderTargets(1, &pBackBufferRTV, pDSV);
	m_pContext->RSSetViewports(1, &BackBufferViewport);

	const float2_t vSourceSize(static_cast<f32_t>(m_iPixelWidth), static_cast<f32_t>(m_iPixelHeight));
	const float2_t vScale(BackBufferViewport.Width / vSourceSize.x, BackBufferViewport.Height / vSourceSize.y);

	if (FAILED(m_pUpscaleShader->Bind_Texture("g_Texture", m_pPixelSRV)) ||
		FAILED(m_pUpscaleShader->Bind_RawValue("g_vSourceSize", &vSourceSize, sizeof(vSourceSize))) ||
		FAILED(m_pUpscaleShader->Bind_RawValue("g_vScale", &vScale, sizeof(vScale))) ||
		FAILED(m_pUpscaleShader->Begin(0)))
		return E_FAIL;

	const uint32_t iStride = sizeof(float2_t), iOffset = 0;
	ID3D11Buffer* pVB = m_pFullScreenVB.Get();
	m_pContext->IASetVertexBuffers(0, 1, &pVB, &iStride, &iOffset);
	m_pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	m_pContext->Draw(3, 0);

	/* 다음 프레임에 이 텍스처를 다시 출력으로 묶으므로 입력에서 빼 둔다 (묶인 채면 D3D가 경고하고 강제로 뺀다) */
	ID3D11ShaderResourceView* pNullSRV = nullptr;
	m_pContext->PSSetShaderResources(0, 1, &pNullSRV);

	return S_OK;
}

void CRenderer::Add_Sprite(const SPRITE_DESC& SpriteDesc)
{
	m_pSpriteBatch->Add_Sprite(SpriteDesc);
}

uint32_t CRenderer::Get_NumSprites() const
{
	return m_pSpriteBatch->Get_NumSprites();
}

uint32_t CRenderer::Get_NumSpriteDrawCalls() const
{
	return m_pSpriteBatch->Get_NumDrawCalls();
}

#ifdef _DEBUG
HRESULT CRenderer::Add_DebugComponent(shared_ptr<CComponent> pDebugComponent)
{
	m_DebugComponent.push_back(pDebugComponent);

	return S_OK;
}
#endif // _DEBUG

HRESULT CRenderer::Render_Group(RENDERGROUP eRenderGroupID)
{
	for (auto& pRenderObject : m_RenderObjects[ETOUI(eRenderGroupID)])
	{
		if (pRenderObject)
			pRenderObject->Render();
	}

	m_RenderObjects[ETOUI(eRenderGroupID)].clear();

	return S_OK;
}

#ifdef _DEBUG

HRESULT CRenderer::Render_Debug()
{
	for (auto& pDebugComponent : m_DebugComponent)
	{
		if (nullptr != pDebugComponent)
			pDebugComponent->Render();
	}
	m_DebugComponent.clear();

	return S_OK;
}

#endif // _DEBUG

unique_ptr<CRenderer> CRenderer::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CRenderer>(new CRenderer(pDevice, pContext));

	if (FAILED(pInstance->Initialize()))
	{
		MSG_BOX("Failed to Created: CRenderer");
		return nullptr;
	}

	return pInstance;
}
