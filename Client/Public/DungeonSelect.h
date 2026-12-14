#pragma once

#include "Client_Defines.h"
#include "UIObject.h"
#include "FieldData.h"

NS_BEGIN(Client)

/* 던전 선택 창 (마을의 던전 입구 포탈을 밟으면 열린다). 원작처럼 지역 지도(800x600, 화면 가운데) 위에 던전 아이콘.
   아이콘 프레임의 캔버스 오프셋 = 지도 위 위치라서 배치 데이터가 따로 없다.
   - 키보드: 방향키 던전 고르기, Space/Enter 입장, Esc 닫기
   - 마우스: 아이콘 클릭 = 선택(이미 고른 아이콘을 다시 누르면 입장), 버튼 클릭 = 입장/닫기
   그리기는 UI 그룹(화면 좌표 = 1배 렌더 타깃 픽셀). 결과(입장/닫기)는 레벨이 Get_Result로 가져가서 처리한다 */
class CDungeonSelect final : public CUIObject
{
public:
	enum class RESULT { NONE, ENTER, CANCEL, END };

private:
	CDungeonSelect(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CDungeonSelect();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	void Open();
	void Close();
	bool_t Is_Open() const { return Is_Visible(); }
	RESULT Get_Result() const { return m_eResult; }
	const DUNGEON_ENTRY* Get_SelectedDungeon() const;

private:
	/* 화면 배치 (렌더 타깃 픽셀). Update(마우스 판정)와 Render가 같은 값을 쓴다 */
	typedef struct tagLayout
	{
		f32_t fViewWidth = {}, fViewHeight = {};
		f32_t fMapLeft = {};				/* 지도 왼쪽 (지도 위 = 0) */
		float4_t vBar = {};					/* 아래 조작 막대 left, top, right, bottom */
		vector<float4_t> Icons;				/* 던전 아이콘 판정 영역 */
		float4_t vEnterButton = {}, vCancelButton = {};
		float2_t vStatus = {};
	} LAYOUT;

	enum class BUTTON { NONE, ENTER, CANCEL, END };

private:
	shared_ptr<CSpriteSheet> m_pFrameCom = { nullptr };		/* ui/selectdungeon02: 제목·난이도·안내 */
	shared_ptr<CSpriteSheet> m_pButtonCom = { nullptr };	/* ui/selectdungeon: 던전으로 가기·마을로 돌아가기 */
	shared_ptr<CSpriteSheet> m_pTextCom = { nullptr };		/* ui/ui_texts: 안내 문구 (tools/make_dungeon_ui.py) */
	shared_ptr<CSpriteSheet> m_pMapCom = { nullptr };		/* 지역 지도 */
	vector<shared_ptr<CSpriteSheet>> m_Icons;				/* 던전별 지도 아이콘 (m_List.Dungeons와 같은 순서) */

	DUNGEON_LIST m_List;
	RESULT m_eResult = { RESULT::NONE };
	uint32_t m_iSelected = {};
	f32_t m_fRefuseTime = {};			/* 못 들어가는 던전에 입장을 누르면 안내를 깜빡인다 */

	int32_t m_iHoverIcon = { -1 };
	BUTTON m_eHoverButton = { BUTTON::NONE };

private:
	LAYOUT Make_Layout() const;
	void Update_Mouse(const LAYOUT& Layout);
	void Handle_Keyboard();
	void Try_Enter();
	bool_t Can_Enter(uint32_t iDungeon) const;

public:
	static unique_ptr<CDungeonSelect> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
