#include "PartyUI.h"

#include "GameInstance.h"
#include "NetSync.h"

namespace
{
	/* ui/popup (원작 sprite_interface2_popup/popup.img) */
	constexpr uint32_t FRAME_WINDOW = 0;				/* 0~8: 창 9조각 */
	constexpr uint32_t FRAME_MENU_INVITE[3] = { 33, 34, 35 };	/* "파티초대" 보통 / 마우스 올림 / 누름 */

	/* ui/commonbtn (원작 sprite_interface/commonbtn01.img) */
	constexpr uint32_t FRAME_YES[3] = { 23, 24, 25 };
	constexpr uint32_t FRAME_NO[3] = { 29, 30, 31 };

	constexpr f32_t NOTICE_TIME = 3.f;
	constexpr f32_t NOTICE_FADE = 0.5f;
	constexpr f32_t BUTTON_W = 53.f, BUTTON_H = 24.f;
	constexpr f32_t INVITE_W = 280.f, INVITE_H = 96.f;

	const float4_t COLOR_TEXT = { 1.f, 1.f, 1.f, 1.f };
	const float4_t COLOR_NAME = { 1.f, 0.85f, 0.35f, 1.f };
	const float4_t COLOR_NOTICE = { 1.f, 0.95f, 0.6f, 1.f };

	/* ui/partyframe (원작 sprite_interface2_party_partyframe partyframe.img) 140x40 틀 안 위치 (실측) */
	constexpr uint32_t FRAME_MEMBER = 17, FRAME_LEADER = 18;
	/* 틀 그림 140x40: 맨 왼쪽·오른쪽 1줄은 투명 → x -1부터 그리면 보이는 테두리가 화면 왼쪽 끝에 붙는다. 가로로 이어 붙임 */
	constexpr f32_t PARTY_X = -1.f, PARTY_Y = 0.f, PARTY_PITCH_X = 138.f, PARTY_FRAME_H = 40.f;
	constexpr f32_t FACE_X = 4.f, FACE_Y = 9.f;				/* 왼쪽 얼굴 칸 */
	constexpr f32_t NAME_X = 37.f, NAME_Y = 8.f;			/* 위쪽 이름 줄 (y 10~21) */
	constexpr f32_t BAR_L = 37.f, BAR_R = 133.f, BAR_T = 25.f, BAR_B = 31.f;	/* 아래 검은 칸 (y 22~35) */
}

CPartyUI::CPartyUI(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CPartyUI::CPartyUI(const CPartyUI& Prototype)
	: CUIObject { Prototype }
{
}

CPartyUI::~CPartyUI()
{
}

HRESULT CPartyUI::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	return S_OK;
}

HRESULT CPartyUI::Initialize(void* pArg)
{
	UIOBJECT_DESC Desc{};
	Desc.isVisible = true;
	Desc.fFadeTime = 0.f;
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	const uint32_t iStatic = ETOUI(LEVEL::STATIC);
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_popup"), TEXT("Com_Sprite_Popup"), m_pPopupCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_commonbtn"), TEXT("Com_Sprite_Button"), m_pButtonCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_partyframe"), TEXT("Com_Sprite_PartyFrame"), m_pFrameCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_party_face"), TEXT("Com_Sprite_Face"), m_pFaceCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_Font"), TEXT("Com_Font"), m_pFontCom)))
		return E_FAIL;

	return S_OK;
}

void CPartyUI::Set_Targets(vector<PICK_TARGET>&& Targets, vector<NAME_TAG>&& NameTags, bool_t isMenuEnabled)
{
	m_Targets = std::move(Targets);
	m_NameTags = std::move(NameTags);
	m_isMenuEnabled = isMenuEnabled;
}

void CPartyUI::Update(f32_t fTimeDelta)
{
	__super::Update(fTimeDelta);

	Update_Notices(fTimeDelta);
	Update_Invite();		/* 초대 창이 메뉴보다 먼저 (창이 떠 있으면 메뉴는 닫힘) */
	Update_Menu();
}

void CPartyUI::Add_Notice(const string& strText)
{
	m_Notices.push_back(NOTICE{ strText, 0.f });
	CGameInstance::Get().Play_Sound("ui_notice");
	while (m_Notices.size() > 4)
		m_Notices.pop_front();
}

void CPartyUI::Update_Notices(f32_t fTimeDelta)
{
	CNetSync& Net = CNetSync::Get();

	/* 서버에서 온 파티 소식 → 문구 */
	vector<CNetSync::PARTY_NOTICE> Notices;
	Net.Pop_PartyNotices(Notices);
	for (auto& Notice : Notices)
	{
		const string strName = Net.Get_Name(Notice.iID);
		using TYPE = CNetSync::PARTY_NOTICE::TYPE;
		switch (Notice.eType)
		{
		case TYPE::JOINED:		Add_Notice(Notice.iID == Net.Get_MyID() ? "파티에 참가했습니다." : strName + "님이 파티에 참가했습니다."); break;
		case TYPE::LEFT:		Add_Notice(strName + "님이 파티를 떠났습니다."); break;
		case TYPE::LEADER:		Add_Notice(strName + "님이 파티장이 되었습니다."); break;
		case TYPE::DISBANDED:	Add_Notice("파티가 해산되었습니다."); break;
		case TYPE::RESULT:
			switch (Notice.eResult)
			{
			case PARTY_RESULT::DECLINED:	Add_Notice(strName + "님이 파티 초대를 거절했습니다."); break;
			case PARTY_RESULT::TIMEOUT:		Add_Notice(strName + "님이 응답하지 않았습니다."); break;
			case PARTY_RESULT::NOT_FOUND:	Add_Notice("대상을 찾을 수 없습니다."); break;
			case PARTY_RESULT::IN_PARTY:	Add_Notice(strName + "님은 이미 파티에 속해 있습니다."); break;
			case PARTY_RESULT::FULL:		Add_Notice("파티 인원이 가득 찼습니다."); break;
			case PARTY_RESULT::NOT_LEADER:	Add_Notice("파티장만 초대할 수 있습니다."); break;
			case PARTY_RESULT::BUSY:		Add_Notice("다른 초대가 진행 중입니다."); break;
			}
			break;
		default:
			break;		/* INVITED는 초대 창이 보여 준다 */
		}
	}

	for (auto& Notice : m_Notices)
		Notice.fTime += fTimeDelta;
	while (!m_Notices.empty() && m_Notices.front().fTime >= NOTICE_TIME)
		m_Notices.pop_front();
}

float4_t CPartyUI::Get_InviteRect() const
{
	const float2_t vView = Get_ViewSize();
	const f32_t fLeft = roundf((vView.x - INVITE_W) * 0.5f), fTop = roundf(vView.y * 0.32f);
	return float4_t(fLeft, fTop, fLeft + INVITE_W, fTop + INVITE_H);
}

void CPartyUI::Update_Invite()
{
	CNetSync& Net = CNetSync::Get();

	/* 새 초대가 오면 창을 연다 (열린 순간 이미 누르고 있던 버튼은 클릭으로 치지 않음) */
	const uint16_t iFrom = Net.Get_InviteFromID();
	if (iFrom != m_iInviteFromID)
	{
		m_iInviteFromID = iFrom;
		if (iFrom)
		{
			m_iMenuTargetID = 0;
			Ignore_CurrentClick();
			CGameInstance::Get().Play_Sound("ui_open");
		}
	}
	if (!m_iInviteFromID)
		return;

	if (Net.Get_InviteElapsed() >= PARTY_INVITE_TIME)
	{
		Net.Answer_Invite(false);
		m_iInviteFromID = 0;
		Add_Notice("응답 시간이 지나 초대를 거절했습니다.");
		return;
	}

	/* 버튼은 누른 버튼 위에서 뗄 때 실행 (원작 버튼과 같음) */
	const float4_t vRect = Get_InviteRect();
	const f32_t fButtonY = vRect.w - BUTTON_H - 12.f;
	const f32_t fCenter = (vRect.x + vRect.z) * 0.5f;
	const float4_t vYes(fCenter - BUTTON_W - 6.f, fButtonY, fCenter - 6.f, fButtonY + BUTTON_H);
	const float4_t vNo(fCenter + 6.f, fButtonY, fCenter + 6.f + BUTTON_W, fButtonY + BUTTON_H);

	if (Is_MouseReleased())
	{
		if (Is_MouseOver(vYes))
		{
			CGameInstance::Get().Play_Sound("ui_click");
			Net.Answer_Invite(true);
			m_iInviteFromID = 0;
		}
		else if (Is_MouseOver(vNo))
		{
			CGameInstance::Get().Play_Sound("ui_close");
			Net.Answer_Invite(false);
			m_iInviteFromID = 0;
		}
	}
}

float4_t CPartyUI::Get_MenuRect() const
{
	return float4_t(m_vMenuPos.x, m_vMenuPos.y, m_vMenuPos.x + 100.f, m_vMenuPos.y + 21.f);
}

void CPartyUI::Update_Menu()
{
	CNetSync& Net = CNetSync::Get();
	if (!m_isMenuEnabled || m_iInviteFromID || !Net.Is_Online())
	{
		m_iMenuTargetID = 0;
		return;
	}

	/* 메뉴가 열려 있음: 메뉴 칸 위에서 떼면 초대, 다른 곳을 누르면 닫고 그 클릭을 아래에서 다시 본다 (다른 캐릭터를 바로 누를 수 있게) */
	if (m_iMenuTargetID)
	{
		const bool_t isTargetHere = any_of(m_Targets.begin(), m_Targets.end(), [this](const PICK_TARGET& T) { return T.iID == m_iMenuTargetID; });
		if (!isTargetHere)
			m_iMenuTargetID = 0;		/* 대상이 다른 곳으로 감 */
		else if (Is_MouseReleased() && Is_MouseOver(Get_MenuRect()))
		{
			Net.Invite_Party(m_iMenuTargetID);
			m_iMenuTargetID = 0;
			return;
		}
		else if (Is_MousePressed() && !Is_MouseOver(Get_MenuRect()))
			m_iMenuTargetID = 0;
		else
			return;
	}

	if (!Is_MousePressed())
		return;

	/* 앞에 그려진 캐릭터부터 (목록 뒤쪽 = 화면 앞쪽) */
	for (auto iter = m_Targets.rbegin(); iter != m_Targets.rend(); ++iter)
	{
		if (!Is_MouseOver(iter->vRect))
			continue;

		if (Net.Is_PartyMember(iter->iID))
			return;		/* 이미 같은 파티 */
		if (!Net.Is_PartyLeader())
		{
			Add_Notice("파티장만 초대할 수 있습니다.");
			return;
		}

		/* 메뉴는 누른 자리 오른쪽 아래. 화면 밖으로 나가지 않게 */
		const float2_t vView = Get_ViewSize();
		m_vMenuPos = float2_t(roundf(min(m_vMouse.x + 4.f, vView.x - 100.f)), roundf(min(m_vMouse.y + 4.f, vView.y - 21.f)));
		m_iMenuTargetID = iter->iID;
		return;
	}
}

HRESULT CPartyUI::Render()
{
	/* 이름표: 월드 좌표(EFFECT 그룹) → 카메라를 따라가고 UI 창보다 아래에 그려진다 */
	for (auto& Tag : m_NameTags)
	{
		CBitmapFont::TEXT_DESC Desc{};
		Desc.vPos = Tag.vPos;
		Desc.vColor = Tag.vColor;
		Desc.eGroup = RENDERGROUP::EFFECT;
		Desc.eAlign = CBitmapFont::ALIGN::CENTER;
		m_pFontCom->Draw(Tag.strName, Desc);
	}

	Render_PartyFrames();

	/* 캐릭터 메뉴 */
	if (m_iMenuTargetID)
	{
		const float4_t vRect = Get_MenuRect();
		const uint32_t iState = Is_MouseOver(vRect) ? (m_isMouseDown ? 2 : 1) : 0;
		Draw_Frame(*m_pPopupCom, FRAME_MENU_INVITE[iState], vRect.x, vRect.y);
	}

	/* 받은 초대 창 */
	if (m_iInviteFromID)
	{
		CNetSync& Net = CNetSync::Get();
		const float4_t vRect = Get_InviteRect();
		const f32_t fCenter = (vRect.x + vRect.z) * 0.5f;
		Draw_NineSlice(*m_pPopupCom, FRAME_WINDOW, vRect);

		const string strName = Net.Get_Name(m_iInviteFromID);
		const f32_t fNameW = m_pFontCom->Measure(strName);
		const string strRest = "님이 파티에 초대했습니다.";
		const f32_t fLineX = roundf(fCenter - (fNameW + m_pFontCom->Measure(strRest)) * 0.5f);
		Draw_Text(*m_pFontCom, strName, fLineX, vRect.y + 16.f, COLOR_NAME);
		Draw_Text(*m_pFontCom, strRest, fLineX + fNameW, vRect.y + 16.f, COLOR_TEXT);

		const int32_t iLeft = static_cast<int32_t>(ceilf(PARTY_INVITE_TIME - Net.Get_InviteElapsed()));
		Draw_Text(*m_pFontCom, "수락하시겠습니까? (" + to_string(max(iLeft, 0)) + ")", fCenter, vRect.y + 36.f, COLOR_TEXT, CBitmapFont::ALIGN::CENTER);

		const f32_t fButtonY = vRect.w - BUTTON_H - 12.f;
		const float4_t vYes(fCenter - BUTTON_W - 6.f, fButtonY, fCenter - 6.f, fButtonY + BUTTON_H);
		const float4_t vNo(fCenter + 6.f, fButtonY, fCenter + 6.f + BUTTON_W, fButtonY + BUTTON_H);
		auto State = [this](const float4_t& r) { return Is_MouseOver(r) ? (m_isMouseDown ? 2u : 1u) : 0u; };
		Draw_Frame(*m_pButtonCom, FRAME_YES[State(vYes)], vYes.x, vYes.y);
		Draw_Frame(*m_pButtonCom, FRAME_NO[State(vNo)], vNo.x, vNo.y);
	}

	/* 알림 문구 (화면 위쪽 가운데, 끝날 때 흐려짐) */
	const float2_t vView = Get_ViewSize();
	f32_t fY = roundf(vView.y * 0.2f);
	if (!m_strStatus.empty())
	{
		/* 글자 뒤 반투명 띠 (밝은 배경에서도 읽히게) */
		const f32_t fWidth = m_pFontCom->Measure(m_strStatus) + 24.f;
		Draw_Rect(float4_t((vView.x - fWidth) * 0.5f, fY - 4.f, (vView.x + fWidth) * 0.5f, fY + m_pFontCom->Get_LineHeight() + 4.f), float4_t(0.f, 0.f, 0.f, 0.55f));
		Draw_Text(*m_pFontCom, m_strStatus, vView.x * 0.5f, fY, COLOR_NOTICE, CBitmapFont::ALIGN::CENTER);
		fY += m_pFontCom->Get_LineHeight() + 10.f;
	}
	for (auto& Notice : m_Notices)
	{
		const f32_t fAlpha = min(1.f, (NOTICE_TIME - Notice.fTime) / NOTICE_FADE);
		Draw_Text(*m_pFontCom, Notice.strText, vView.x * 0.5f, fY, float4_t(COLOR_NOTICE.x, COLOR_NOTICE.y, COLOR_NOTICE.z, fAlpha), CBitmapFont::ALIGN::CENTER);
		fY += m_pFontCom->Get_LineHeight() + 2.f;
	}

	return S_OK;
}

f32_t CPartyUI::Get_PartyFramesBottom()
{
	return PARTY_Y + PARTY_FRAME_H;
}

void CPartyUI::Render_PartyFrames() const
{
	const CNetSync& Net = CNetSync::Get();
	if (!Net.Is_InParty())
		return;

	/* 원작과 같이 나를 포함한 파티 전원: 1번(맨 왼쪽) = 파티장, 그 옆은 들어온 순서.
	   서버 목록이 이미 들어온 순서(파티장 = 초대한 사람 또는 승계된 가장 먼저 들어온 사람)지만, 파티장 칸은 명시적으로 맨 앞에 */
	const uint16_t iLeaderID = Net.Get_PartyLeaderID();
	vector<uint16_t> Order;
	Order.reserve(Net.Get_PartyMembers().size());
	Order.push_back(iLeaderID);
	for (const uint16_t iID : Net.Get_PartyMembers())
		if (iID != iLeaderID)
			Order.push_back(iID);

	uint32_t iRow = 0;
	for (const uint16_t iID : Order)
	{
		const bool_t isMe = (iID == Net.Get_MyID());
		const CNetSync::MEMBER* pMember = isMe ? nullptr : Net.Find_Member(iID);
		const bool_t isHere = isMe || (pMember && Net.Is_SamePlace(*pMember));
		const int32_t iHP = isMe ? m_iMyHP : (pMember ? pMember->iHP : -1);
		const int32_t iMaxHP = isMe ? m_iMyMaxHP : (pMember ? pMember->iMaxHP : 0);
		const f32_t fAlpha = isHere ? 1.f : 0.55f;			/* 다른 장소(세리아 방 등)에 있으면 흐리게 */
		const float4_t vDim(1.f, 1.f, 1.f, fAlpha);
		const f32_t fX = PARTY_X + PARTY_PITCH_X * iRow++, fY = PARTY_Y;

		Draw_Frame(*m_pFrameCom, iID == iLeaderID ? FRAME_LEADER : FRAME_MEMBER, fX, fY, vDim);
		Draw_Frame(*m_pFaceCom, 0, fX + FACE_X, fY + FACE_Y, vDim);
		Draw_Text(*m_pFontCom, Net.Get_Name(iID), fX + NAME_X, fY + NAME_Y, float4_t(1.f, 1.f, 1.f, fAlpha));

		/* HP 막대: 뒤 어두운 빨강, 앞 빨강, 위 1px 밝게 */
		Draw_Rect(float4_t(fX + BAR_L, fY + BAR_T, fX + BAR_R, fY + BAR_B), float4_t(0.22f, 0.04f, 0.04f, fAlpha));
		if (iHP >= 0 && iMaxHP > 0)
		{
			const f32_t fRatio = clamp(static_cast<f32_t>(iHP) / iMaxHP, 0.f, 1.f);
			const f32_t fRight = fX + BAR_L + roundf((BAR_R - BAR_L) * fRatio);
			Draw_Rect(float4_t(fX + BAR_L, fY + BAR_T, fRight, fY + BAR_B), float4_t(0.85f, 0.14f, 0.12f, fAlpha));
			Draw_Rect(float4_t(fX + BAR_L, fY + BAR_T, fRight, fY + BAR_T + 1.f), float4_t(1.f, 0.55f, 0.5f, fAlpha));
		}
	}
}

unique_ptr<CPartyUI> CPartyUI::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CPartyUI>(new CPartyUI(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CPartyUI");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CPartyUI::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CPartyUI>(new CPartyUI(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CPartyUI");
		return nullptr;
	}

	return pInstance;
}
