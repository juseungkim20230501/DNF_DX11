#include "SpriteBatch.h"

#include "GameInstance.h"

CSpriteBatch::CSpriteBatch(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: m_pDevice { pDevice }
	, m_pContext { pContext }
{
}

CSpriteBatch::~CSpriteBatch()
{
}

HRESULT CSpriteBatch::Initialize()
{
	/* 정점 버퍼: 매 프레임 CPU가 다시 채우므로 DYNAMIC */
	D3D11_BUFFER_DESC VertexBufferDesc{};
	VertexBufferDesc.ByteWidth = sizeof(VTXSPRITE) * 4 * MAX_SPRITES;
	VertexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	VertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	VertexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	if (FAILED(m_pDevice->CreateBuffer(&VertexBufferDesc, nullptr, &m_pVB)))
		return E_FAIL;

	/* 인덱스 버퍼: 사각형마다 같은 패턴이므로 한 번만 만든다 */
	unique_ptr<uint16_t[]> pIndices = make_unique<uint16_t[]>(6 * MAX_SPRITES);
	for (uint32_t i = 0; i < MAX_SPRITES; ++i)
	{
		const uint16_t iBase = static_cast<uint16_t>(i * 4);
		pIndices[i * 6 + 0] = iBase + 0;
		pIndices[i * 6 + 1] = iBase + 1;
		pIndices[i * 6 + 2] = iBase + 2;
		pIndices[i * 6 + 3] = iBase + 0;
		pIndices[i * 6 + 4] = iBase + 2;
		pIndices[i * 6 + 5] = iBase + 3;
	}

	D3D11_BUFFER_DESC IndexBufferDesc{};
	IndexBufferDesc.ByteWidth = sizeof(uint16_t) * 6 * MAX_SPRITES;
	IndexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
	IndexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

	D3D11_SUBRESOURCE_DATA IndexInitialData{};
	IndexInitialData.pSysMem = pIndices.get();

	if (FAILED(m_pDevice->CreateBuffer(&IndexBufferDesc, &IndexInitialData, &m_pIB)))
		return E_FAIL;

	m_pShader = CShader::Create(m_pDevice, m_pContext, TEXT("../ShaderFiles/Shader_Sprite.hlsl"), VTXSPRITE::Elements, VTXSPRITE::iNumElements);
	if (!m_pShader)
		return E_FAIL;

	for (auto& Sprites : m_Sprites)
		Sprites.reserve(256);

	return S_OK;
}

void CSpriteBatch::Add_Sprite(const SPRITE_DESC& SpriteDesc)
{
	if (!SpriteDesc.pSRV ||
		SpriteDesc.eGroup < RENDERGROUP::BACKGROUND ||
		SpriteDesc.eGroup >= RENDERGROUP::END)
		return;

	m_Sprites[ETOUI(SpriteDesc.eGroup)].push_back(SpriteDesc);
}

HRESULT CSpriteBatch::Flush()
{
	m_iNumSprites = 0;
	m_iNumDrawCalls = 0;

	if (FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", CGameInstance::Get().Get_Transform(D3DTS::VIEW))))
		return E_FAIL;
	if (FAILED(m_pShader->Bind_Matrix("g_ProjMatrix", CGameInstance::Get().Get_Transform(D3DTS::PROJ))))
		return E_FAIL;

	ID3D11Buffer* pVBs[] = { m_pVB.Get() };
	uint32_t iStrides[] = { sizeof(VTXSPRITE) };
	uint32_t iOffsets[] = { 0 };

	m_pContext->IASetVertexBuffers(0, 1, pVBs, iStrides, iOffsets);
	m_pContext->IASetIndexBuffer(m_pIB.Get(), DXGI_FORMAT_R16_UINT, 0);
	m_pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	for (uint32_t i = 0; i < ETOUI(RENDERGROUP::END); ++i)
	{
		/* 캐릭터·몬스터는 바닥 깊이(y)가 작은(화면 위쪽) 것부터 그려야 앞뒤가 맞는다.
		   같은 y끼리는 넣은 순서(무기 뒤 → 몸 → 무기 앞)를 지켜야 하므로 stable_sort */
		if (RENDERGROUP::ACTOR == static_cast<RENDERGROUP>(i))
		{
			stable_sort(m_Sprites[i].begin(), m_Sprites[i].end(),
				[](const SPRITE_DESC& Src, const SPRITE_DESC& Dst) { return Src.fSortY < Dst.fSortY; });
		}

		/* UI는 카메라를 따라가지 않는다: 뷰를 단위 행렬로 (좌표 = 화면, 픽셀 화면이 켜져 있으면 그 렌더 타깃 픽셀) */
		if (RENDERGROUP::UI == static_cast<RENDERGROUP>(i) && !m_Sprites[i].empty())
		{
			float4x4_t IdentityMatrix{};
			XMStoreFloat4x4(&IdentityMatrix, XMMatrixIdentity());
			if (FAILED(m_pShader->Bind_Matrix("g_ViewMatrix", &IdentityMatrix)))
				return E_FAIL;
		}

		if (FAILED(Draw_Group(m_Sprites[i])))
			return E_FAIL;

		m_Sprites[i].clear();
	}

	return S_OK;
}

HRESULT CSpriteBatch::Draw_Group(vector<SPRITE_DESC>& Sprites)
{
	const uint32_t iNumSprites = static_cast<uint32_t>(Sprites.size());

	/* 정점 버퍼보다 많으면 나눠서 그린다 */
	for (uint32_t iStart = 0; iStart < iNumSprites; iStart += MAX_SPRITES)
	{
		if (FAILED(Draw_Chunk(Sprites.data() + iStart, min(MAX_SPRITES, iNumSprites - iStart))))
			return E_FAIL;
	}

	m_iNumSprites += iNumSprites;

	return S_OK;
}

HRESULT CSpriteBatch::Draw_Chunk(const SPRITE_DESC* pSprites, uint32_t iNumSprites)
{
	/* 1) 정점 채우기 */
	D3D11_MAPPED_SUBRESOURCE MappedResource{};
	if (FAILED(m_pContext->Map(m_pVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &MappedResource)))
		return E_FAIL;

	VTXSPRITE* pVertices = static_cast<VTXSPRITE*>(MappedResource.pData);

	for (uint32_t i = 0; i < iNumSprites; ++i)
	{
		const SPRITE_DESC& Sprite = pSprites[i];

		f32_t fU0 = Sprite.vUVOffset.x;
		f32_t fU1 = Sprite.vUVOffset.x + Sprite.vUVScale.x;
		const f32_t fV0 = Sprite.vUVOffset.y;
		const f32_t fV1 = Sprite.vUVOffset.y + Sprite.vUVScale.y;

		if (Sprite.isFlipX)
			swap(fU0, fU1);

		const float2_t vUVs[4] = { { fU0, fV0 }, { fU1, fV0 }, { fU1, fV1 }, { fU0, fV1 } };

		for (uint32_t j = 0; j < 4; ++j)
		{
			pVertices[i * 4 + j].vPosition = float3_t(Sprite.vPoints[j].x, Sprite.vPoints[j].y, 0.f);
			pVertices[i * 4 + j].vTexcoord = vUVs[j];
			pVertices[i * 4 + j].vColor = Sprite.vColor;
			pVertices[i * 4 + j].vUVRect = Sprite.vUVRect;
		}
	}

	m_pContext->Unmap(m_pVB.Get(), 0);

	/* 2) 텍스처·pass가 같은 구간끼리 한 번에 그린다. 외곽선은 두께(fExpand)까지 같아야 한 구간 */
	uint32_t iRunStart = 0;

	for (uint32_t i = 1; i <= iNumSprites; ++i)
	{
		const SPRITE_DESC& Run = pSprites[iRunStart];
		if (i < iNumSprites &&
			pSprites[i].pSRV == Run.pSRV &&
			pSprites[i].ePass == Run.ePass &&
			(SPRITE_PASS::OUTLINE != Run.ePass || pSprites[i].fExpand == Run.fExpand))
			continue;

		if (FAILED(m_pShader->Bind_Texture("g_Texture", Run.pSRV)))
			return E_FAIL;

		/* 외곽선 두께 = 사각형을 넓힌 양. 값을 C++ 한 곳(그리는 쪽의 fExpand)에서만 정한다 */
		if (SPRITE_PASS::OUTLINE == Run.ePass)
		{
			const int32_t iOutlineWidth = static_cast<int32_t>(Run.fExpand);
			if (FAILED(m_pShader->Bind_RawValue("g_iOutlineWidth", &iOutlineWidth, sizeof(int32_t))))
				return E_FAIL;
		}

		if (FAILED(m_pShader->Begin(ETOUI(Run.ePass))))
			return E_FAIL;

		m_pContext->DrawIndexed((i - iRunStart) * 6, iRunStart * 6, 0);
		++m_iNumDrawCalls;

		iRunStart = i;
	}

	return S_OK;
}

unique_ptr<CSpriteBatch> CSpriteBatch::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CSpriteBatch>(new CSpriteBatch(pDevice, pContext));

	if (FAILED(pInstance->Initialize()))
	{
		MSG_BOX("Failed to Created: CSpriteBatch");
		return nullptr;
	}

	return pInstance;
}
