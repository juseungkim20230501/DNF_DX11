#pragma once

#include "Engine_Defines.h"

NS_BEGIN(Engine)

/* 한 프레임 동안 스프라이트 요청을 모았다가 그룹별로 정렬하고,
   동적 정점 버퍼 하나에 채운 뒤 텍스처가 바뀔 때만 Draw를 끊는다. */
class CSpriteBatch final
{
private:
	CSpriteBatch(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	~CSpriteBatch();

public:
	HRESULT Initialize();
	void Add_Sprite(const SPRITE_DESC& SpriteDesc);
	HRESULT Flush();

public:
	uint32_t Get_NumSprites() const { return m_iNumSprites; }
	uint32_t Get_NumDrawCalls() const { return m_iNumDrawCalls; }

private:
	static constexpr uint32_t MAX_SPRITES = { 4096 };

private:
	ComPtr<ID3D11Device> m_pDevice = { nullptr };
	ComPtr<ID3D11DeviceContext> m_pContext = { nullptr };
	ComPtr<ID3D11Buffer> m_pVB = { nullptr };
	ComPtr<ID3D11Buffer> m_pIB = { nullptr };
	unique_ptr<class CShader> m_pShader = { nullptr };

private:
	vector<SPRITE_DESC> m_Sprites[ETOUI(RENDERGROUP::END)];

	/* 지난 프레임 통계 (ImGui 표시용) */
	uint32_t m_iNumSprites = {};
	uint32_t m_iNumDrawCalls = {};

private:
	HRESULT Draw_Group(vector<SPRITE_DESC>& Sprites);
	HRESULT Draw_Chunk(const SPRITE_DESC* pSprites, uint32_t iNumSprites);

public:
	static unique_ptr<CSpriteBatch> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
};

NS_END
