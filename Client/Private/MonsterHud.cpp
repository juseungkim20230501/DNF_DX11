#include "MonsterHud.h"

#include "GameInstance.h"
#include "Monster.h"
#include "PartyUI.h"

namespace
{
	/* ui/monster_hp (원작 sprite_interface_newstyle_windows_monster_hp monster_hp_ver2.img) */
	typedef struct tagBarStyle
	{
		uint32_t iFrame;			/* 틀 */
		f32_t fFrameW;
		f32_t fBarX, fBarY;			/* 틀 그림 왼쪽 위 기준 막대 자리 (실측) */
		uint32_t iEmpty;			/* 빈 막대 */
		uint32_t iWhite;			/* 깎인 부분 (흰색) */
		uint32_t iColors[5];		/* 줄 색: 빨강, 주황, 초록, 파랑, 보라 */
	} BAR_STYLE;

	constexpr BAR_STYLE STYLE_NORMAL = { 1, 525.f, 33.f, 22.f, 32, 7, { 2, 3, 4, 5, 6 } };		/* 489x9 */
	constexpr BAR_STYLE STYLE_BOSS = { 11, 534.f, 42.f, 22.f, 12, 18, { 13, 14, 15, 16, 17 } };	/* 489x20 */

	constexpr f32_t BELOW_PARTY_GAP = 4.f;		/* 파티원 창 자리 밑으로 이만큼 띄움 (파티가 없어도 같은 위치) */
	constexpr f32_t TRAIL_DELAY = 0.35f;		/* 맞고 나서 흰 부분이 줄기 시작할 때까지 */
	constexpr f32_t TRAIL_SPEED = 3.f;			/* 초당 줄 몇 개만큼 줄어드나 */
	constexpr f32_t HIDE_IDLE_TIME = 8.f;		/* 이만큼 안 때리면 숨김 */
	constexpr f32_t HIDE_DEAD_TIME = 1.2f;		/* 죽은 뒤 이만큼 보여 주고 숨김 */
}

CMonsterHud::CMonsterHud(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CMonsterHud::CMonsterHud(const CMonsterHud& Prototype)
	: CUIObject { Prototype }
{
}

CMonsterHud::~CMonsterHud()
{
}

HRESULT CMonsterHud::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	return S_OK;
}

HRESULT CMonsterHud::Initialize(void* pArg)
{
	UIOBJECT_DESC Desc{};
	Desc.isVisible = true;
	Desc.fFadeTime = 0.f;
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	const uint32_t iStatic = ETOUI(LEVEL::STATIC);
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_monster_hp"), TEXT("Com_Sprite_MonsterHP"), m_pSheetCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_Font"), TEXT("Com_Font"), m_pFontCom)))
		return E_FAIL;

	return S_OK;
}

void CMonsterHud::Set_Target(const shared_ptr<CMonster>& pMonster)
{
	if (m_pTarget.lock() != pMonster)
	{
		/* 다른 몬스터로 바뀜: 흰 막대는 지금 HP에서 시작 (이번에 깎인 양은 Update에서 보임) */
		m_pTarget = pMonster;
		m_fTrailHP = static_cast<f32_t>(pMonster->Get_HP());
		m_fDeadTime = 0.f;
	}
	m_fIdleTime = 0.f;
	m_fTrailDelay = TRAIL_DELAY;
}

void CMonsterHud::Update(f32_t fTimeDelta)
{
	__super::Update(fTimeDelta);

	auto pMonster = m_pTarget.lock();
	if (!pMonster)
		return;

	m_fIdleTime += fTimeDelta;
	if (pMonster->Get_HP() <= 0)
		m_fDeadTime += fTimeDelta;
	if (m_fIdleTime >= HIDE_IDLE_TIME || m_fDeadTime >= HIDE_DEAD_TIME)
	{
		m_pTarget.reset();
		return;
	}

	/* 흰 막대: 잠깐 멈췄다가 지금 HP까지 줄어든다 (회복되면 바로 맞춤) */
	const f32_t fHP = static_cast<f32_t>(max(0, pMonster->Get_HP()));
	const f32_t fLineHP = static_cast<f32_t>(pMonster->Get_MaxHP()) / pMonster->Get_Data().iHPLines;
	if (m_fTrailHP < fHP)
		m_fTrailHP = fHP;
	else if ((m_fTrailDelay -= fTimeDelta) <= 0.f)
		m_fTrailHP = max(fHP, m_fTrailHP - fLineHP * TRAIL_SPEED * fTimeDelta);
}

HRESULT CMonsterHud::Render()
{
	auto pMonster = m_pTarget.lock();
	if (!pMonster)
		return S_OK;

	const CMonster::MONSTER_DATA& Data = pMonster->Get_Data();
	const BAR_STYLE& Style = Data.isBoss ? STYLE_BOSS : STYLE_NORMAL;
	const f32_t fX = 0.f, fY = CPartyUI::Get_PartyFramesBottom() + BELOW_PARTY_GAP;		/* 화면 왼쪽 끝, 높이 고정 */
	Draw_Frame(*m_pSheetCom, Style.iFrame, fX, fY);

	/* 지금 몇 번째 줄인가: 남은 줄 수 = ceil(HP / 줄 HP), 그 줄 안에서 채워진 비율 */
	const uint32_t iLines = Data.iHPLines;
	const f32_t fLineHP = static_cast<f32_t>(max(1, pMonster->Get_MaxHP())) / iLines;
	const f32_t fHP = static_cast<f32_t>(max(0, pMonster->Get_HP()));
	const uint32_t iLeft = static_cast<uint32_t>(ceilf(fHP / fLineHP - 1e-4f));		/* 0 = 다 깎임 */
	const f32_t fBarX = fX + Style.fBarX, fBarY = fY + Style.fBarY;
	const auto Color = [&](uint32_t iLine) { return Style.iColors[(iLine - 1) % 5]; };	/* 줄 번호 1부터 */

	/* 뒤: 다음 줄 색 (마지막 줄이면 빈 막대) */
	Draw_Frame(*m_pSheetCom, iLeft >= 2 ? Color(iLeft - 1) : Style.iEmpty, fBarX, fBarY);

	if (iLeft >= 1)
	{
		const f32_t fFill = (fHP - fLineHP * (iLeft - 1)) / fLineHP;

		/* 흰 부분: 지금 끝에서 흰 막대 끝까지 (흰 막대가 윗줄에 있으면 이 줄 끝까지).
		   잘라 그리기(vCrop)는 잘린 왼쪽만큼 알아서 옮겨 그리므로 그리는 위치는 막대 왼쪽 끝 그대로 */
		const f32_t fTrailFill = (m_fTrailHP >= fLineHP * iLeft) ? 1.f : (m_fTrailHP - fLineHP * (iLeft - 1)) / fLineHP;
		if (fTrailFill > fFill)
			Draw_FrameCrop(*m_pSheetCom, Style.iWhite, fBarX, fBarY, float4_t(fFill, 0.f, fTrailFill, 1.f));

		Draw_FrameCrop(*m_pSheetCom, Color(iLeft), fBarX, fBarY, float4_t(0.f, 0.f, fFill, 1.f));
	}
	else if (m_fTrailHP > 0.f)
		Draw_FrameCrop(*m_pSheetCom, Style.iWhite, fBarX, fBarY, float4_t(0.f, 0.f, min(1.f, m_fTrailHP / fLineHP), 1.f));

	/* 이름 (막대 위 왼쪽), 남은 줄 수 (오른쪽) */
	Draw_Text(*m_pFontCom, Data.strDisplayName, fBarX + 2.f, fY + 3.f);
	if (iLines > 1 && iLeft >= 1)
		Draw_Text(*m_pFontCom, "x" + to_string(iLeft), fBarX + 487.f, fY + 3.f, float4_t(1.f, 0.85f, 0.35f, 1.f), CBitmapFont::ALIGN::RIGHT);

	return S_OK;
}

unique_ptr<CMonsterHud> CMonsterHud::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CMonsterHud>(new CMonsterHud(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CMonsterHud");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CMonsterHud::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CMonsterHud>(new CMonsterHud(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CMonsterHud");
		return nullptr;
	}

	return pInstance;
}
