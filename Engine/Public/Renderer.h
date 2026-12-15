#pragma once

#include "GameObject.h"

NS_BEGIN(Engine)

class CRenderer final
{
private:
	CRenderer(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	~CRenderer();

public:
	HRESULT Initialize();
	HRESULT Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<CGameObject> pRenderObject);
	HRESULT Draw();
	void Add_Sprite(const SPRITE_DESC& SpriteDesc);
	uint32_t Get_NumSprites() const;
	uint32_t Get_NumSpriteDrawCalls() const;

	/* 픽셀 화면: 월드를 iWidth x iHeight 렌더 타깃에 1배로 그린 뒤 백 버퍼 크기로 확대한다 (0, 0 = 끔, 백 버퍼에 바로 그림).
	   크기가 바뀔 때만 렌더 타깃을 다시 만든다 */
	HRESULT Set_PixelScreen(uint32_t iWidth, uint32_t iHeight);
	bool_t Get_PixelScreen(uint32_t& iOutWidth, uint32_t& iOutHeight) const { iOutWidth = m_iPixelWidth; iOutHeight = m_iPixelHeight; return m_iPixelWidth && m_iPixelHeight; }

#ifdef _DEBUG
	HRESULT Add_DebugComponent(shared_ptr<CComponent> pDebugComponent);
#endif // _DEBUG

private:
	ComPtr<ID3D11Device> m_pDevice = { nullptr };
	ComPtr<ID3D11DeviceContext> m_pContext = { nullptr };
	list<shared_ptr<CGameObject>> m_RenderObjects[ETOUI(RENDERGROUP::END)];
	unique_ptr<class CSpriteBatch> m_pSpriteBatch = { nullptr };

	/* 픽셀 화면 (Set_PixelScreen) */
	uint32_t m_iPixelWidth = {}, m_iPixelHeight = {};
	ComPtr<ID3D11Texture2D> m_pPixelTexture = { nullptr };
	ComPtr<ID3D11RenderTargetView> m_pPixelRTV = { nullptr };
	ComPtr<ID3D11ShaderResourceView> m_pPixelSRV = { nullptr };
	unique_ptr<class CShader> m_pUpscaleShader = { nullptr };
	ComPtr<ID3D11Buffer> m_pFullScreenVB = { nullptr };

#ifdef _DEBUG
	list<shared_ptr<CComponent>> m_DebugComponent;
#endif // _DEBUG

private:
	HRESULT Render_Group(RENDERGROUP eRenderGroupID);
	HRESULT Draw_World();
	HRESULT Ready_Upscale();
	HRESULT Upscale(ID3D11RenderTargetView* pBackBufferRTV, ID3D11DepthStencilView* pDSV, const D3D11_VIEWPORT& BackBufferViewport);

#ifdef _DEBUG
private:
	HRESULT Render_Debug();
#endif // _DEBUG

public:
	static unique_ptr<CRenderer> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
};

NS_END
