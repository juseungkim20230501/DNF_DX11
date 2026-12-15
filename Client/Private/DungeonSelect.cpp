#include "DungeonSelect.h"

#include "GameInstance.h"

namespace
{
	/* ui/selectdungeon02 프레임 번호 (원작 IMG 순서 그대로) */
	constexpr uint32_t FRAME_TITLE = 80;		/* "Map Select" 막대 800x72 */

	/* ui/selectdungeon 버튼: 보통 / 마우스 올림 / 누름 (같은 캔버스 안에 있어 오프셋을 지켜서 그린다) */
	constexpr uint32_t FRAME_ENTER[3] = { 17, 18, 19 };		/* 던전으로 가기 */
	constexpr uint32_t FRAME_CANCEL[3] = { 20, 21, 22 };	/* 마을로 돌아가기 */

	/* 지도 아이콘 (원작 sprite_worldmap_act1/<던전>.img) */
	constexpr uint32_t ICON_NORMAL = 0;			/* 이름 + 썸네일 + 지도 핀 */
	constexpr uint32_t ICON_GLOW = 1;			/* 고른 아이콘 뒤 빛 테두리 */
	constexpr uint32_t ICON_LOCKED = 4;			/* 회색 작은 아이콘 */

	/* ui/ui_texts */
	constexpr uint32_t TEXT_NOT_READY = 0;		/* 준비 중인 던전입니다 */

	constexpr f32_t MAP_W = 800.f;
	constexpr f32_t REFUSE_BLINK_TIME = 0.8f;
}

CDungeonSelect::CDungeonSelect(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CDungeonSelect::~CDungeonSelect()
{
}

HRESULT CDungeonSelect::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	/* 던전 목록은 원본이 한 번 읽고 복제본은 복사해서 쓴다 (필드 레벨마다 창을 새로 만들어도 파일을 다시 읽지 않음) */
	if (FAILED(Load_DungeonList(m_List)))
		return E_FAIL;

	return S_OK;
}

HRESULT CDungeonSelect::Initialize(void* pArg)
{
	/* 처음엔 닫혀 있다. 크기는 화면 전체 (그리는 배치는 Make_Layout이 화면 크기로 정함) */
	UIOBJECT_DESC Desc{};
	Desc.isVisible = false;
	Desc.fFadeTime = 0.15f;
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	const uint32_t iStatic = ETOUI(LEVEL::STATIC);
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_selectdungeon02"), TEXT("Com_Sprite_Frame"), m_pFrameCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_selectdungeon"), TEXT("Com_Sprite_Button"), m_pButtonCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_ui_texts"), TEXT("Com_Sprite_Text"), m_pTextCom)))
		return E_FAIL;

	/* 지도·아이콘 시트는 dungeons.json이 정한다 (로더가 같은 목록으로 프로토타입을 만들어 둠) */
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_") + To_Wide(m_List.strMap), TEXT("Com_Sprite_Map"), m_pMapCom)))
		return E_FAIL;

	for (uint32_t i = 0; i < m_List.Dungeons.size(); ++i)
	{
		shared_ptr<CSpriteSheet> pIcon = { nullptr };
		if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_") + To_Wide(m_List.Dungeons[i].strIcon),
			TEXT("Com_Sprite_Icon") + to_wstring(i), pIcon)))
			return E_FAIL;
		m_Icons.push_back(pIcon);
	}

	return S_OK;
}

void CDungeonSelect::Open()
{
	Set_Visible(true);
	m_eResult = RESULT::NONE;
	m_fRefuseTime = 0.f;
	Ignore_CurrentClick();
	if (m_iSelected >= m_List.Dungeons.size())
		m_iSelected = 0;
	CGameInstance::Get().Play_Sound("ui_open");
}

void CDungeonSelect::Close()
{
	Set_Visible(false);
	m_eResult = RESULT::NONE;
}

const DUNGEON_ENTRY* CDungeonSelect::Get_SelectedDungeon() const
{
	return m_iSelected < m_List.Dungeons.size() ? &m_List.Dungeons[m_iSelected] : nullptr;
}

bool_t CDungeonSelect::Can_Enter(uint32_t iDungeon) const
{
	return iDungeon < m_List.Dungeons.size() && !m_List.Dungeons[iDungeon].strLevelFile.empty();
}

void CDungeonSelect::Try_Enter()
{
	if (Can_Enter(m_iSelected))
		m_eResult = RESULT::ENTER;
	else
	{
		m_fRefuseTime = REFUSE_BLINK_TIME;
		CGameInstance::Get().Play_Sound("ui_refuse");
	}
}

void CDungeonSelect::Update(f32_t fTimeDelta)
{
	if (!Is_Visible() || RESULT::NONE != m_eResult)
		return;

	__super::Update(fTimeDelta);		/* 페이드 · 마우스 */
	m_fRefuseTime = max(m_fRefuseTime - fTimeDelta, 0.f);

	const uint32_t iPrevSelected = m_iSelected;
	Handle_Keyboard();
	if (RESULT::NONE == m_eResult)
		Update_Mouse(Make_Layout());

	/* 소리: 고른 던전이 바뀜 / 입장 / 닫기 (거절은 Try_Enter) */
	CGameInstance& GameInstance = CGameInstance::Get();
	if (RESULT::ENTER == m_eResult)
		GameInstance.Play_Sound("ui_click");
	else if (RESULT::CANCEL == m_eResult)
		GameInstance.Play_Sound("ui_close");
	else if (iPrevSelected != m_iSelected)
		GameInstance.Play_Sound("ui_move");
}

void CDungeonSelect::Handle_Keyboard()
{
	CGameInstance& GameInstance = CGameInstance::Get();
	const uint32_t iNumDungeons = static_cast<uint32_t>(m_List.Dungeons.size());

	/* 던전 고르기: ↑← 이전, ↓→ 다음 (목록 순서, 끝에서 처음으로 돈다) */
	if ((GameInstance.Key_Down(DIK_UP) || GameInstance.Key_Down(DIK_LEFT)) && iNumDungeons > 0)
		m_iSelected = (m_iSelected + iNumDungeons - 1) % iNumDungeons;
	if ((GameInstance.Key_Down(DIK_DOWN) || GameInstance.Key_Down(DIK_RIGHT)) && iNumDungeons > 0)
		m_iSelected = (m_iSelected + 1) % iNumDungeons;

	if (GameInstance.Key_Down(DIK_SPACE) || GameInstance.Key_Down(DIK_RETURN) || GameInstance.Key_Down(DIK_NUMPADENTER))
		Try_Enter();
	if (GameInstance.Key_Down(DIK_ESCAPE))
		m_eResult = RESULT::CANCEL;
}

void CDungeonSelect::Update_Mouse(const LAYOUT& Layout)
{
	/* 마우스 위치·누름 상태는 CUIObject::Update가 갱신했다. 여기서는 무엇 위에 있는지와 클릭 처리 */
	m_iHoverIcon = -1;
	m_eHoverButton = BUTTON::NONE;

	const bool_t isPressed = Is_MousePressed();
	const bool_t isReleased = Is_MouseReleased();

	/* 아이콘이 겹치면 나중에 그린 것(위에 있는 것)이 먼저 */
	for (uint32_t i = 0; i < Layout.Icons.size(); ++i)
	{
		if (Is_MouseOver(Layout.Icons[i]))
			m_iHoverIcon = static_cast<int32_t>(i);
	}
	if (Is_MouseOver(Layout.vEnterButton))
		m_eHoverButton = BUTTON::ENTER;
	else if (Is_MouseOver(Layout.vCancelButton))
		m_eHoverButton = BUTTON::CANCEL;

	/* 누르는 순간: 슬롯 선택, 난이도 화살표 (상자 왼쪽 절반 = 이전, 오른쪽 절반 = 다음) */
	if (isPressed)
	{
		/* 고른 아이콘을 다시 누르면 입장 */
		if (m_iHoverIcon >= 0)
		{
			if (static_cast<uint32_t>(m_iHoverIcon) == m_iSelected)
				Try_Enter();
			else
				m_iSelected = static_cast<uint32_t>(m_iHoverIcon);
		}
	}

	/* 버튼은 뗄 때 그 버튼 위면 실행 (누른 채 밖으로 빼면 취소되는 보통 버튼 동작) */
	if (isReleased)
	{
		if (BUTTON::ENTER == m_eHoverButton)
			Try_Enter();
		else if (BUTTON::CANCEL == m_eHoverButton)
			m_eResult = RESULT::CANCEL;
	}
}

CDungeonSelect::LAYOUT CDungeonSelect::Make_Layout() const
{
	LAYOUT Layout{};

	const float2_t vView = Get_ViewSize();
	Layout.fViewWidth = vView.x;
	Layout.fViewHeight = vView.y;

	/* 지도는 가운데 (원작 800x600 지도, 화면이 더 넓으면 양옆은 어둡게) */
	const f32_t fMapLeft = roundf((Layout.fViewWidth - MAP_W) * 0.5f);
	Layout.fMapLeft = fMapLeft;

	for (uint32_t i = 0; i < m_Icons.size(); ++i)
		Layout.Icons.push_back(Get_CanvasRect(*m_Icons[i], Can_Enter(i) ? ICON_NORMAL : ICON_LOCKED, fMapLeft, 0.f));

	/* 아래 막대 한 줄: 왼쪽 = 상태 안내, 오른쪽 = 버튼 */
	const f32_t fBarTop = Layout.fViewHeight - 44.f;
	Layout.vBar = float4_t(fMapLeft, fBarTop, fMapLeft + MAP_W, Layout.fViewHeight);

	const f32_t fRowY = fBarTop + 7.f;
	Layout.vStatus = float2_t(fMapLeft + 20.f, fRowY + 7.f);
	/* 버튼 캔버스 (202x41, 155x38) 안의 실제 버튼 영역으로 판정 */
	Layout.vCancelButton = float4_t(fMapLeft + MAP_W - 16.f - 142.f, fRowY + 2.f, fMapLeft + MAP_W - 16.f, fRowY + 2.f + 27.f);
	Layout.vEnterButton = float4_t(Layout.vCancelButton.x - 12.f - 190.f, fRowY, Layout.vCancelButton.x - 12.f, fRowY + 30.f);

	return Layout;
}

HRESULT CDungeonSelect::Render()
{
	const LAYOUT Layout = Make_Layout();
	/* 알파는 CUIObject 그리기 도우미가 페이드 값을 곱한다 */
	auto Tint = [](f32_t fBright, f32_t fA = 1.f) { return float4_t(fBright, fBright, fBright, fA); };
	const f32_t fMapLeft = Layout.fMapLeft, fMapRight = fMapLeft + MAP_W;

	/* 지도 + 양옆 어둡게 (마을이 비쳐 보임) */
	Draw_Rect(float4_t(0.f, 0.f, fMapLeft, Layout.fViewHeight), float4_t(0.f, 0.f, 0.f, 0.85f));
	Draw_Rect(float4_t(fMapRight, 0.f, Layout.fViewWidth, Layout.fViewHeight), float4_t(0.f, 0.f, 0.f, 0.85f));
	Draw_Canvas(*m_pMapCom, 0, fMapLeft, 0.f, Tint(1.f));
	Draw_Frame(*m_pFrameCom, FRAME_TITLE, fMapLeft, 0.f, Tint(1.f));

	/* 던전 아이콘: 고른 것 = 뒤에 빛 테두리 + 난이도 띠, 마우스만 올림 = 흐린 빛 테두리, 못 들어감 = 회색 작은 아이콘.
	   고른 아이콘은 겹쳐도 보이게 맨 나중에 그린다 */
	const uint32_t iNumIcons = static_cast<uint32_t>(m_Icons.size());
	auto Draw_Icon = [&](uint32_t i) {
		const CSpriteSheet& Icon = *m_Icons[i];
		if (!Can_Enter(i))
		{
			Draw_Canvas(Icon, ICON_LOCKED, fMapLeft, 0.f, Tint(1.f));
			return;
		}

		const bool_t isSelected = (i == m_iSelected);
		if (isSelected || static_cast<int32_t>(i) == m_iHoverIcon)
			Draw_Canvas(Icon, ICON_GLOW, fMapLeft, 0.f, Tint(1.f, isSelected ? 1.f : 0.5f));
		Draw_Canvas(Icon, ICON_NORMAL, fMapLeft, 0.f, Tint(isSelected ? 1.f : 0.85f));
	};
	for (uint32_t i = 0; i < iNumIcons; ++i)
	{
		if (i != m_iSelected)
			Draw_Icon(i);
	}
	if (m_iSelected < iNumIcons)
		Draw_Icon(m_iSelected);

	/* 아래 조작 막대 */
	const float4_t& vBar = Layout.vBar;
	Draw_Rect(vBar, float4_t(0.04f, 0.035f, 0.03f, 0.82f));
	Draw_Rect(float4_t(vBar.x, vBar.y, vBar.z, vBar.y + 1.f), float4_t(0.55f, 0.47f, 0.3f, 1.f));

	/* 못 들어가는 던전: 안내 (입장을 누르면 깜빡임) */
	if (!Can_Enter(m_iSelected))
	{
		const f32_t fBlink = m_fRefuseTime > 0.f && fmodf(m_fRefuseTime, 0.2f) < 0.1f ? 0.4f : 1.f;
		Draw_Frame(*m_pTextCom, TEXT_NOT_READY, Layout.vStatus.x, Layout.vStatus.y, Tint(fBlink));
	}

	/* 버튼: 보통 / 마우스 올림 / 누름. 못 들어가는 던전이면 입장 버튼을 어둡게 */
	auto Draw_Button = [&](const uint32_t (&Frames)[3], const float4_t& vHit, BUTTON eButton, f32_t fBright) {
		const bool_t isHover = (eButton == m_eHoverButton);
		const uint32_t iFrame = isHover ? (m_isMouseDown ? Frames[2] : Frames[1]) : Frames[0];
		/* 버튼 프레임들은 같은 캔버스(왼쪽 위 = 판정 영역 - (7, 7)) 안의 오프셋을 가진다 */
		Draw_Canvas(*m_pButtonCom, iFrame, vHit.x - 7.f, vHit.y - 7.f, Tint(fBright));
	};
	Draw_Button(FRAME_ENTER, Layout.vEnterButton, BUTTON::ENTER, Can_Enter(m_iSelected) ? 1.f : 0.45f);
	Draw_Button(FRAME_CANCEL, Layout.vCancelButton, BUTTON::CANCEL, 1.f);

	return S_OK;
}

unique_ptr<CDungeonSelect> CDungeonSelect::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CDungeonSelect>(new CDungeonSelect(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CDungeonSelect");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CDungeonSelect::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CDungeonSelect>(new CDungeonSelect(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CDungeonSelect");
		return nullptr;
	}

	return pInstance;
}
