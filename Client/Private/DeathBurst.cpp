#include "DeathBurst.h"

#include "GameInstance.h"

CDeathBurst::CDeathBurst(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CDeathBurst::~CDeathBurst()
{
}

HRESULT CDeathBurst::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CDeathBurst::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)) || nullptr == pArg)
		return E_FAIL;

	auto pDesc = static_cast<DEATHBURST_DESC*>(pArg);
	m_vCenter = pDesc->vPosition;

	if (FAILED(__super::Add_Component(pDesc->iLevel, TEXT("Prototype_Component_SpriteSheet_Common_") + pDesc->strPieces, TEXT("Com_Sprite_Piece"), m_pPieceCom)))
		return E_FAIL;
	if (FAILED(__super::Add_Component(pDesc->iLevel, TEXT("Prototype_Component_SpriteSheet_Common_monsterdieflash"), TEXT("Com_Sprite_Flash"), m_pFlashCom)))
		return E_FAIL;

	/* 파편: 날아가던 방향으로 70%, 반대로 30%. 큰 조각은 적게, 작은 조각은 많이 */
	CGameInstance& GameInstance = CGameInstance::Get();
	auto Range = [&](f32_t fMin, f32_t fMax) { return GameInstance.Random(fMin, fMax); };
	const uint32_t iNumFrames = max(1u, m_pPieceCom->Get_NumFrames());

	m_Pieces.resize(pDesc->iCount);
	for (uint32_t i = 0; i < pDesc->iCount; ++i)
	{
		PIECE& Piece = m_Pieces[i];
		const f32_t fSide = (Range(0.f, 1.f) < 0.7f) ? pDesc->fDir : -pDesc->fDir;

		Piece.vPosition = float3_t(m_vCenter.x + Range(-10.f, 10.f), m_vCenter.y + Range(-4.f, 4.f), m_vCenter.z + Range(-12.f, 12.f));
		Piece.vVelocity = float3_t(fSide * Range(60.f, 280.f), Range(-70.f, 70.f), Range(250.f, 600.f));
		Piece.fAngle = Range(0.f, XM_2PI);
		Piece.fSpin = Range(-12.f, 12.f);
		Piece.iFrame = min(iNumFrames - 1, static_cast<uint32_t>(sqrtf(Range(0.f, 1.f)) * iNumFrames));
		Piece.isResting = false;
	}

	return S_OK;
}

void CDeathBurst::Update(f32_t fTimeDelta)
{
	m_fTime += fTimeDelta;
	if (m_fTime >= LIFE_TIME)
	{
		Set_Dead();
		return;
	}

	for (auto& Piece : m_Pieces)
	{
		if (Piece.isResting)
			continue;

		Piece.vVelocity.z -= GRAVITY * fTimeDelta;
		Piece.vPosition.x = clamp(Piece.vPosition.x + Piece.vVelocity.x * fTimeDelta, g_fFloorLeft, g_fFloorRight);
		Piece.vPosition.y = clamp(Piece.vPosition.y + Piece.vVelocity.y * fTimeDelta, g_fFloorTop, g_fFloorBottom);
		Piece.vPosition.z += Piece.vVelocity.z * fTimeDelta;
		Piece.fAngle += Piece.fSpin * fTimeDelta;

		/* 바닥: 빠르면 튀어 오르고(속도·회전 감소), 느리면 그 자리에 멈춘다 */
		if (Piece.vPosition.z <= 0.f)
		{
			Piece.vPosition.z = 0.f;
			if (-Piece.vVelocity.z > REST_SPEED)
			{
				Piece.vVelocity = float3_t(Piece.vVelocity.x * 0.55f, Piece.vVelocity.y * 0.55f, -Piece.vVelocity.z * BOUNCE);
				Piece.fSpin *= 0.5f;
			}
			else
				Piece.isResting = true;
		}
	}
}

void CDeathBurst::Late_Update(f32_t fTimeDelta)
{
	CGameInstance::Get().Add_RenderObject(RENDERGROUP::ACTOR, static_pointer_cast<CGameObject>(shared_from_this()));
}

HRESULT CDeathBurst::Render()
{
	const f32_t fAlpha = (m_fTime > LIFE_TIME - FADE_TIME) ? max(0.f, (LIFE_TIME - m_fTime) / FADE_TIME) : 1.f;

	CSpriteSheet::DRAW_DESC DrawDesc{};

	for (auto& Piece : m_Pieces)
	{
		const CSpriteSheet::SPRITE_FRAME* pFrame = m_pPieceCom->Get_Frame(Piece.iFrame);
		if (!pFrame)
			continue;

		/* 조각 중심을 기준점으로 회전 */
		DrawDesc.iFrame = Piece.iFrame;
		DrawDesc.vPivot = float2_t(pFrame->vOffset.x + pFrame->vSize.x * 0.5f, pFrame->vOffset.y + pFrame->vSize.y * 0.5f);

		/* 그림자: 바닥(z = 0)에 납작하게 */
		DrawDesc.vFootPos = float2_t(roundf(Piece.vPosition.x), roundf(Piece.vPosition.y));
		DrawDesc.vTransform = float4_t(0.8f, 0.f, 0.f, 0.3f);
		DrawDesc.vColor = float4_t(0.f, 0.f, 0.f, 0.35f * fAlpha);
		DrawDesc.eGroup = RENDERGROUP::SHADOW;
		DrawDesc.ePass = SPRITE_PASS::NORMAL;
		m_pPieceCom->Draw(DrawDesc);

		/* 조각: 회전 (x' = x cos - y sin, y' = x sin + y cos), 깊이 정렬은 바닥 y */
		const f32_t fCos = cosf(Piece.fAngle), fSin = sinf(Piece.fAngle);
		DrawDesc.vFootPos = float2_t(roundf(Piece.vPosition.x), roundf(Piece.vPosition.y - Piece.vPosition.z));
		DrawDesc.vTransform = float4_t(fCos, -fSin, fSin, fCos);
		DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, fAlpha);
		DrawDesc.eGroup = RENDERGROUP::ACTOR;
		DrawDesc.fSortY = Piece.vPosition.y;
		m_pPieceCom->Draw(DrawDesc);
	}

	/* 섬광: 터지는 순간 커지며 사라진다 (가산) */
	if (m_fTime < FLASH_TIME)
	{
		const f32_t fRatio = m_fTime / FLASH_TIME;
		const f32_t fScale = 0.6f + 0.8f * fRatio;
		const CSpriteSheet::SPRITE_FRAME* pFrame = m_pFlashCom->Get_Frame(0);
		if (pFrame)
		{
			DrawDesc.iFrame = 0;
			DrawDesc.vPivot = float2_t(pFrame->vOffset.x + pFrame->vSize.x * 0.5f, pFrame->vOffset.y + pFrame->vSize.y * 0.5f);
			DrawDesc.vFootPos = float2_t(roundf(m_vCenter.x), roundf(m_vCenter.y - m_vCenter.z));
			DrawDesc.vTransform = float4_t(fScale, 0.f, 0.f, fScale);
			DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, 1.f - fRatio);
			DrawDesc.eGroup = RENDERGROUP::EFFECT;
			DrawDesc.ePass = SPRITE_PASS::ADDITIVE;
			m_pFlashCom->Draw(DrawDesc);
		}
	}

	return S_OK;
}

unique_ptr<CDeathBurst> CDeathBurst::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CDeathBurst>(new CDeathBurst(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CDeathBurst");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CDeathBurst::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CDeathBurst>(new CDeathBurst(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CDeathBurst");
		return nullptr;
	}

	return pInstance;
}
