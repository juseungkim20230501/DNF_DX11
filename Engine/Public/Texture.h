#pragma once

#include "Component.h"

NS_BEGIN(Engine)

class ENGINE_DLL CTexture final : public CComponent
{
private:
	CTexture(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CTexture();

public:
	virtual HRESULT Initialize_Prototype(const tchar_t* pTextureFilePath, uint32_t iNumTextures);
	virtual HRESULT Initialize(void* pArg) override;

public:
	HRESULT Bind_ShaderResource(shared_ptr<class CShader> pShader, const char_t* pConstantName, uint32_t iTextureIndex);
	ComPtr<ID3D11ShaderResourceView> Get_SRV(uint32_t iTextureIndex = 0) const;

private:
	vector<ComPtr<ID3D11ShaderResourceView>> m_Textures;
	uint32_t m_iNumTextures = {};

public:
	static unique_ptr<CTexture> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pTextureFilePath, uint32_t iNumTextures);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END