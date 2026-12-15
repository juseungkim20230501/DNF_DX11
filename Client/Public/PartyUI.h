#pragma once

#include "Client_Defines.h"
#include "UIObject.h"

NS_BEGIN(Client)

/* 파티 UI (배포 빌드에서도 동작하는 스프라이트 UI. 원작 인터페이스 그림 + 비트맵 글꼴)
   - 이름표: 캐릭터 머리 위에 이름 (월드 좌표, 다른 UI 창보다 아래)
   - 다른 캐릭터 클릭 → 원작 우클릭 메뉴 칸 "파티초대" → 누르면 서버로 초대
   - 받은 초대 창: "OOO님이 파티에 초대했습니다" + [예] [아니오], 10초 뒤 자동 거절
   - 알림 문구: 거절됨·참가·탈퇴·해산 등 (화면 위쪽에 잠깐)
   - 파티원 창: 화면 왼쪽 위 모서리부터 가로로 파티 전원(나 포함, 1번 = 파티장, 그다음 들어온 순서) (원작 partyframe 틀 + 얼굴 + 이름 + HP). 다른 장소에 있으면 흐리게

   무엇을 누를 수 있고 이름을 어디에 그릴지는 레벨이 매 프레임 알려 준다(Set_Targets) → 이 UI는 캐릭터·카메라를 모른다 */
class CPartyUI final : public CUIObject
{
public:
	/* 클릭할 수 있는 다른 캐릭터 (UI 픽셀 사각형) */
	typedef struct tagPickTarget
	{
		uint16_t	iID = 0;
		float4_t	vRect = {};
	} PICK_TARGET;

	/* 이름표 (월드 좌표: 글자 가운데 위. 머리 위) */
	typedef struct tagNameTag
	{
		string		strName;
		float2_t	vPos = {};
		float4_t	vColor = { 1.f, 1.f, 1.f, 1.f };
	} NAME_TAG;

private:
	CPartyUI(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CPartyUI(const CPartyUI& Prototype);

public:
	virtual ~CPartyUI();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* 레벨이 매 프레임 (Update 전). isMenuEnabled = 이 레벨에서 초대 메뉴를 쓸 수 있나 (다른 창이 열려 있으면 false) */
	void Set_Targets(vector<PICK_TARGET>&& Targets, vector<NAME_TAG>&& NameTags, bool_t isMenuEnabled);
	/* 파티원 창의 내 칸 HP (내 HP는 네트워크로 받지 않으므로 레벨이 로컬 플레이어 값을 넣는다) */
	void Set_MyHP(int32_t iHP, int32_t iMaxHP) { m_iMyHP = iHP; m_iMyMaxHP = iMaxHP; }
	/* 계속 떠 있는 파티 상태 문구 ("파티원을 기다리는 중 (1/2)" 등). 알림 줄 맨 위, 비우면 안 그림 */
	void Set_Status(const string& strStatus) { m_strStatus = strStatus; }
	/* 마우스가 이 UI 위에 있거나 창이 떠 있음 → 레벨이 다른 클릭 처리를 하지 않게 */
	bool_t Is_Busy() const { return m_iMenuTargetID != 0 || m_iInviteFromID != 0; }

	/* 파티원 창 자리의 아래 끝 (파티가 없어도 같은 값). 몬스터 HP 막대가 항상 그 밑 고정 위치에 온다 */
	/* 이름표 글자 줄 높이 (레벨이 머리 위에 띄울 때) */
	f32_t Get_LineHeight() const { return m_pFontCom ? m_pFontCom->Get_LineHeight() : 0.f; }
	static f32_t Get_PartyFramesBottom();

private:
	void Update_Notices(f32_t fTimeDelta);
	void Update_Menu();
	void Update_Invite();
	float4_t Get_MenuRect() const;
	float4_t Get_InviteRect() const;
	void Add_Notice(const string& strText);
	void Render_PartyFrames() const;

private:
	shared_ptr<CSpriteSheet>	m_pPopupCom = { nullptr };		/* ui/popup: 메뉴 칸(파티초대 33~35), 창 9조각(0~8) */
	shared_ptr<CSpriteSheet>	m_pButtonCom = { nullptr };		/* ui/commonbtn: 예 23~25, 아니오 29~31 */
	shared_ptr<CSpriteSheet>	m_pFrameCom = { nullptr };		/* ui/partyframe: 파티원 틀 (17 은색, 18 파티장 금색 별) */
	shared_ptr<CSpriteSheet>	m_pFaceCom = { nullptr };		/* ui/party_face: 귀검사 얼굴 30x26 */
	shared_ptr<CBitmapFont>		m_pFontCom = { nullptr };

	vector<PICK_TARGET>			m_Targets;
	vector<NAME_TAG>			m_NameTags;
	bool_t						m_isMenuEnabled = { false };
	int32_t						m_iMyHP = { -1 }, m_iMyMaxHP = {};

	/* 메뉴: 누른 캐릭터 번호(0 = 닫힘)와 메뉴 왼쪽 위 */
	uint16_t					m_iMenuTargetID = { 0 };
	float2_t					m_vMenuPos = {};

	/* 받은 초대 창 (0 = 없음) */
	uint16_t					m_iInviteFromID = { 0 };
	f32_t						m_fInviteOpenTime = {};

	typedef struct tagNotice
	{
		string		strText;
		f32_t		fTime = {};
	} NOTICE;
	deque<NOTICE>				m_Notices;
	string						m_strStatus;

public:
	static unique_ptr<CPartyUI> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
