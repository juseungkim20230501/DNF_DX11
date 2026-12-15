#include "Hud.h"

#include "GameInstance.h"
#include "Player.h"

namespace
{
	/* ui/hud (원작 sprite_interface2_hud_2026 hud.img) */
	constexpr uint32_t FRAME_HUD = 2;			/* 378x86: HP 구슬 · 가운데 판 · MP 구슬 */
	constexpr uint32_t FRAME_SLOT = 13;			/* 28x28 빈 슬롯 칸 */
	constexpr f32_t HUD_W = 378.f;
	constexpr f32_t HUD_VISIBLE_H = 78.f;		/* 그림 높이 86 중 아래 8줄은 거의 투명한 그림자 → 보이는 부분(0~77)이 화면 맨 아래에 붙게 */

	/* HUD 그림 안 위치 (그림 왼쪽 위 기준, 실측) */
	constexpr f32_t ORB_HP_X = 15.f, ORB_MP_X = 310.f, ORB_Y = 16.f;	/* 54x54 액체 왼쪽 위 */
	constexpr f32_t ORB_SIZE = 54.f;
	constexpr f32_t SLOT_X = 90.f, SLOT_Y = 20.f, SLOT_PITCH = 34.f, SLOT_SIZE = 28.f;

	/* ui/hpmp_vessel: 1~32 = 회색 액체 텍스처 애니메이션 */
	constexpr uint32_t VESSEL_FIRST = 1, VESSEL_COUNT = 32;
	constexpr f32_t VESSEL_FPS = 16.f;

	constexpr f32_t READY_FLASH_TIME = 0.25f;
	constexpr f32_t HP_FOLLOW_SPEED = 6.f;		/* 초당 차이의 몇 배만큼 따라가나 */

	const char* const SLOT_KEYS[6] = { "A", "S", "D", "F", "G", "H" };
}

CHud::CHud(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CHud::CHud(const CHud& Prototype)
	: CUIObject { Prototype }
{
}

CHud::~CHud()
{
}

HRESULT CHud::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	return S_OK;
}

HRESULT CHud::Initialize(void* pArg)
{
	UIOBJECT_DESC Desc{};
	Desc.isVisible = true;
	Desc.fFadeTime = 0.f;
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	const uint32_t iStatic = ETOUI(LEVEL::STATIC);
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_hud"), TEXT("Com_Sprite_Hud"), m_pHudCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_hpmp_vessel"), TEXT("Com_Sprite_Vessel"), m_pVesselCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_skillicon_swordman"), TEXT("Com_Sprite_Icon"), m_pIconCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_Font"), TEXT("Com_Font"), m_pFontCom)))
		return E_FAIL;

	return S_OK;
}

float2_t CHud::Get_Origin() const
{
	const float2_t vView = Get_ViewSize();
	return float2_t(floorf((vView.x - HUD_W) * 0.5f), vView.y - HUD_VISIBLE_H);
}

void CHud::Update(f32_t fTimeDelta)
{
	__super::Update(fTimeDelta);
	m_fTime += fTimeDelta;

	auto pPlayer = m_pPlayer.lock();
	if (!pPlayer)
		return;

	/* HP 구슬: 깎이거나 회복되면 부드럽게 따라감 (레벨이 바뀌면 처음 값부터) */
	const f32_t fHP = static_cast<f32_t>(pPlayer->Get_HP());
	if (m_fShownHP < 0.f)
		m_fShownHP = fHP;
	else
		m_fShownHP += (fHP - m_fShownHP) * min(1.f, HP_FOLLOW_SPEED * fTimeDelta);

	/* 쿨타임이 끝나는 순간 그 칸을 반짝 */
	for (uint32_t i = 0; i < QUICKSLOT_COUNT && i < 6; ++i)
	{
		const string& strSkill = pPlayer->Get_QuickSlot().Get_Skill(i);
		const f32_t fCooldown = strSkill.empty() ? 0.f : pPlayer->Get_Cooldown(strSkill);
		if (m_fPrevCooldown[i] > 0.f && fCooldown <= 0.f)
			m_fReadyFlash[i] = READY_FLASH_TIME;
		m_fPrevCooldown[i] = fCooldown;
		m_fReadyFlash[i] = max(0.f, m_fReadyFlash[i] - fTimeDelta);
	}
}

void CHud::Render_Orb(f32_t fX, f32_t fY, f32_t fRatio, const float4_t& vColor) const
{
	/* 위쪽 (1 - 비율)을 잘라내고 아래만 그린다 = 아래에서부터 차오름 */
	fRatio = clamp(fRatio, 0.f, 1.f);
	if (fRatio <= 0.f)
		return;
	const uint32_t iFrame = VESSEL_FIRST + static_cast<uint32_t>(m_fTime * VESSEL_FPS) % VESSEL_COUNT;
	const f32_t fCut = 1.f - fRatio;
	Draw_FrameCrop(*m_pVesselCom, iFrame, fX, fY, float4_t(0.f, fCut, 1.f, 1.f), vColor);		/* 잘린 위쪽만큼은 vCrop이 알아서 내려 그림 */
}

HRESULT CHud::Render()
{
	auto pPlayer = m_pPlayer.lock();
	if (!pPlayer)
		return S_OK;

	const float2_t vO = Get_Origin();
	Draw_Frame(*m_pHudCom, FRAME_HUD, vO.x, vO.y);

	/* HP · MP 구슬 */
	const f32_t fMaxHP = static_cast<f32_t>(max(1, pPlayer->Get_MaxHP()));
	Render_Orb(vO.x + ORB_HP_X, vO.y + ORB_Y, m_fShownHP / fMaxHP, float4_t(1.f, 0.18f, 0.15f, 1.f));
	Render_Orb(vO.x + ORB_MP_X, vO.y + ORB_Y, 1.f, float4_t(0.3f, 0.5f, 1.f, 1.f));
	Draw_Text(*m_pFontCom, to_string(max(0, pPlayer->Get_HP())), vO.x + ORB_HP_X + ORB_SIZE * 0.5f, vO.y + ORB_Y + ORB_SIZE * 0.5f - 7.f,
		float4_t(1.f, 1.f, 1.f, 1.f), CBitmapFont::ALIGN::CENTER);

	/* 퀵슬롯 */
	for (uint32_t i = 0; i < QUICKSLOT_COUNT && i < 6; ++i)
	{
		const f32_t fX = vO.x + SLOT_X + SLOT_PITCH * i, fY = vO.y + SLOT_Y;
		Draw_Frame(*m_pHudCom, FRAME_SLOT, fX, fY);

		const string& strSkill = pPlayer->Get_QuickSlot().Get_Skill(i);
		const ACTION_DESC* pAction = strSkill.empty() ? nullptr : pPlayer->Find_Action(strSkill);
		if (pAction && pAction->iIcon >= 0)
			Draw_Frame(*m_pIconCom, static_cast<uint32_t>(pAction->iIcon), fX, fY);

		/* 쿨타임: 남은 비율만큼 위에서부터 어둡게 + 남은 초 */
		const f32_t fCooldown = strSkill.empty() ? 0.f : pPlayer->Get_Cooldown(strSkill);
		if (pAction && fCooldown > 0.f && pAction->fCooldown > 0.f)
		{
			const f32_t fRatio = min(1.f, fCooldown / pAction->fCooldown);
			Draw_Rect(float4_t(fX, fY, fX + SLOT_SIZE, fY + roundf(SLOT_SIZE * fRatio)), float4_t(0.f, 0.f, 0.f, 0.65f));
			Draw_Rect(float4_t(fX, fY + roundf(SLOT_SIZE * fRatio), fX + SLOT_SIZE, fY + SLOT_SIZE), float4_t(0.f, 0.f, 0.f, 0.25f));

			char szTime[16] = {};
			if (fCooldown >= 1.f)
				snprintf(szTime, sizeof(szTime), "%d", static_cast<int32_t>(ceilf(fCooldown)));
			else
				snprintf(szTime, sizeof(szTime), "%.1f", fCooldown);
			Draw_Text(*m_pFontCom, szTime, fX + SLOT_SIZE * 0.5f, fY + 7.f, float4_t(1.f, 0.95f, 0.6f, 1.f), CBitmapFont::ALIGN::CENTER);
		}
		if (m_fReadyFlash[i] > 0.f)
			Draw_Rect(float4_t(fX, fY, fX + SLOT_SIZE, fY + SLOT_SIZE), float4_t(1.f, 1.f, 1.f, 0.7f * m_fReadyFlash[i] / READY_FLASH_TIME));

		/* 키 이름 (칸 아래) */
		Draw_Text(*m_pFontCom, SLOT_KEYS[i], fX + SLOT_SIZE * 0.5f, fY + SLOT_SIZE + 3.f, float4_t(0.8f, 0.8f, 0.8f, 1.f), CBitmapFont::ALIGN::CENTER);
	}

	return S_OK;
}

unique_ptr<CHud> CHud::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CHud>(new CHud(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CHud");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CHud::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CHud>(new CHud(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CHud");
		return nullptr;
	}

	return pInstance;
}
