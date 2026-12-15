#include "DamageFont.h"

#include "GameInstance.h"

#include <fstream>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

static const char* const STYLE_NAMES[ETOUI(CDamageFont::STYLE::END)] = { "monster", "player" };

CDamageFont::CDamageFont(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CDamageFont::~CDamageFont()
{
}

HRESULT CDamageFont::Initialize_Prototype()
{
	/* 파일이 없거나 깨져도 기본값으로 동작한다 */
	Load_Settings(TEXT("../Resources/Data/damage_font.json"));

	return S_OK;
}

HRESULT CDamageFont::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)) || nullptr == pArg)
		return E_FAIL;

	auto pDesc = static_cast<DAMAGEFONT_DESC*>(pArg);

	if (FAILED(__super::Add_Component(pDesc->iLevel, TEXT("Prototype_Component_SpriteSheet_Common_damagefont"), TEXT("Com_Sprite_Font"), m_pFontCom)))
		return E_FAIL;

	return S_OK;
}

HRESULT CDamageFont::Load_Settings(const tchar_t* pFilePath)
{
	ifstream File(pFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded() || !Json.is_object())
		return E_FAIL;

	if (Json.contains("styles") && Json["styles"].is_object())
	{
		for (uint32_t i = 0; i < ETOUI(STYLE::END); ++i)
			m_tSettings.iStyleFrame[i] = Json["styles"].value(STYLE_NAMES[i], m_tSettings.iStyleFrame[i]);
	}
	m_tSettings.fSpacing = Json.value("spacing", m_tSettings.fSpacing);
	m_tSettings.fLife = max(0.05f, Json.value("life", m_tSettings.fLife));
	m_tSettings.fFade = clamp(Json.value("fade", m_tSettings.fFade), 0.f, m_tSettings.fLife);
	m_tSettings.fRise = Json.value("rise", m_tSettings.fRise);
	m_tSettings.fPopScale = Json.value("pop_scale", m_tSettings.fPopScale);
	m_tSettings.fPopTime = Json.value("pop_time", m_tSettings.fPopTime);
	if (Json.contains("jitter") && Json["jitter"].is_array() && Json["jitter"].size() >= 2)
	{
		m_tSettings.fJitterX = max(0.f, Json["jitter"][0].get<f32_t>());
		m_tSettings.fJitterZ = max(0.f, Json["jitter"][1].get<f32_t>());
	}

	return S_OK;
}

void CDamageFont::Add(const float3_t& vHeadPos, int32_t iValue, STYLE eStyle, const void* pTarget)
{
	if (iValue <= 0 || eStyle >= STYLE::END)
		return;

	/* 숫자마다 따로 뜬다 (겹쳐도 됨). 같은 자리에만 뜨지 않게 좌우·위로 조금씩 랜덤 */
	uniform_real_distribution<f32_t> RandX(-m_tSettings.fJitterX, m_tSettings.fJitterX);
	uniform_real_distribution<f32_t> RandZ(0.f, m_tSettings.fJitterZ);
	float3_t vPos = vHeadPos;
	vPos.x += roundf(RandX(m_Random));
	const f32_t fBaseHeight = roundf(RandZ(m_Random));

	m_Texts.push_back({ vPos, iValue, eStyle, 0.f, pTarget, fBaseHeight });
}

void CDamageFont::Update(f32_t fTimeDelta)
{
	for (auto& Text : m_Texts)
		Text.fTime += fTimeDelta;

	m_Texts.erase(remove_if(m_Texts.begin(), m_Texts.end(),
		[&](const DAMAGE_TEXT& Text) { return Text.fTime >= m_tSettings.fLife; }), m_Texts.end());
}

void CDamageFont::Late_Update(f32_t fTimeDelta)
{
	if (!m_Texts.empty())
		CGameInstance::Get().Add_RenderObject(RENDERGROUP::ACTOR, static_pointer_cast<CGameObject>(shared_from_this()));
}

f32_t CDamageFont::Get_Height(const DAMAGE_TEXT& Text) const
{
	return Text.fBaseHeight + m_tSettings.fRise * (Text.fTime / m_tSettings.fLife);
}

f32_t CDamageFont::Measure(const string& strDigits, uint32_t iFirstFrame) const
{
	f32_t fWidth = {};
	for (size_t i = 0; i < strDigits.size(); ++i)
	{
		const CSpriteSheet::SPRITE_FRAME* pFrame = m_pFontCom->Get_Frame(iFirstFrame + (strDigits[i] - '0'));
		if (!pFrame)
			continue;
		fWidth += pFrame->vOffset.x + pFrame->vSize.x;
		if (i + 1 < strDigits.size())
			fWidth += m_tSettings.fSpacing;
	}
	return fWidth;
}

HRESULT CDamageFont::Render()
{
	const SETTINGS& S = m_tSettings;

	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.eGroup = RENDERGROUP::EFFECT;
	DrawDesc.ePass = SPRITE_PASS::NORMAL;

	for (auto& Text : m_Texts)
	{
		const string strDigits = to_string(Text.iValue);
		const uint32_t iFirstFrame = S.iStyleFrame[ETOUI(Text.eStyle)];

		/* 크기: 처음 fPopScale배에서 1배로 빠르게 줄어든다 (끝에서 천천히) */
		f32_t fScale = 1.f;
		if (Text.fTime < S.fPopTime && S.fPopTime > 0.f)
		{
			const f32_t fRemain = 1.f - Text.fTime / S.fPopTime;
			fScale = 1.f + (S.fPopScale - 1.f) * fRemain * fRemain;
		}

		const f32_t fRise = Get_Height(Text);
		const f32_t fAlpha = (Text.fTime > S.fLife - S.fFade && S.fFade > 0.f) ? max(0.f, (S.fLife - Text.fTime) / S.fFade) : 1.f;

		/* 숫자 전체의 가운데 아래를 기준점으로 크기를 바꾼다. 1배일 때는 정수 픽셀에 맞춰 번지지 않게 */
		float2_t vAnchor = float2_t(Text.vPosition.x, Text.vPosition.y - Text.vPosition.z - fRise);
		if (1.f == fScale)
			vAnchor = float2_t(roundf(vAnchor.x), roundf(vAnchor.y));

		const f32_t fHalfWidth = Measure(strDigits, iFirstFrame) * 0.5f;
		f32_t fCursor = {};		/* 숫자 왼쪽 끝부터 이 자릿수 캔버스 왼쪽까지 */

		for (char cDigit : strDigits)
		{
			const uint32_t iFrame = iFirstFrame + (cDigit - '0');
			const CSpriteSheet::SPRITE_FRAME* pFrame = m_pFontCom->Get_Frame(iFrame);
			if (!pFrame)
				continue;

			/* 기준점(캔버스 좌표) = 숫자 가운데 아래. 자릿수마다 캔버스 원점이 다르므로 그만큼 옮긴다 */
			DrawDesc.iFrame = iFrame;
			DrawDesc.vPivot = float2_t(fHalfWidth - fCursor, pFrame->vOffset.y + pFrame->vSize.y);
			DrawDesc.vFootPos = vAnchor;
			DrawDesc.vTransform = float4_t(fScale, 0.f, 0.f, fScale);
			DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, fAlpha);
			DrawDesc.fSortY = Text.vPosition.y;
			m_pFontCom->Draw(DrawDesc);

			fCursor += pFrame->vOffset.x + pFrame->vSize.x + S.fSpacing;
		}
	}

	return S_OK;
}

unique_ptr<CDamageFont> CDamageFont::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CDamageFont>(new CDamageFont(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CDamageFont");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CDamageFont::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CDamageFont>(new CDamageFont(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CDamageFont");
		return nullptr;
	}

	return pInstance;
}
