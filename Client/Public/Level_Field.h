#pragma once

#include "Client_Defines.h"
#include "Level.h"
#include "FieldData.h"
#include "FieldActors.h"
#include "FieldNetwork.h"
#include "CombatResolver.h"

namespace Engine { class CScreenFade; }

NS_BEGIN(Client)

class CLevel_Field final : public CLevel
{
private:
	CLevel_Field(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CLevel_Field();

public:
	/* eLevel: 세리아 방·엘븐가드·던전 중 하나 (차이는 Resources/Data/levels/<이름>.json), ePrevLevel: 어디서 왔나 */
	virtual HRESULT Initialize(LEVEL eLevel, LEVEL ePrevLevel);
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

private:
	LEVEL m_eLevel = { LEVEL::END };
	LEVEL m_ePrevLevel = { LEVEL::END };
	FIELD_DATA m_Data;
	shared_ptr<class CCamera_Player> m_pCamera = { nullptr };	/* Layer_Camera. 로컬 플레이어를 따라간다 (디버그 그리기·맵 창이 값을 읽고 고친다) */
	shared_ptr<class CBackGround> m_pBackGround = { nullptr };	/* 맵 편집 창이 레이어를 고친다 */
	bool_t m_isMapSaved = { false };
	/* 맵 오브젝트 편집: 켜면 화면 클릭으로 고르고 끌어서 옮긴다 */
	bool_t m_isEditObjects = { false };
	int32_t m_iSelectedObject = { -1 };
	bool_t m_isDraggingObject = { false };
	float2_t m_vDragOffset = {};			/* 잡은 점 - 오브젝트 위치 (월드) */
	int32_t m_iPaletteIndex = {};
	LEVEL m_eNextLevel = { LEVEL::END };	/* 이번 Update 끝에 넘어갈 레벨 (포탈·클리어) */
	/* 던전 선택 창 ("ui": "dungeon_select" 포탈을 밟으면 연다). 닫은 뒤에는 포탈 밖으로 나갔다 와야 다시 열린다 */
	shared_ptr<class CDungeonSelect> m_pDungeonSelect = { nullptr };
	shared_ptr<class CDamageFont> m_pDamageFont = { nullptr };	/* 맞을 때마다 숫자를 넣는다 */
	shared_ptr<class CHitEffect> m_pHitEffect = { nullptr };	/* 맞을 때마다 피격 이펙트를 넣는다 */
	shared_ptr<class CHud> m_pHud = { nullptr };				/* 내 HP·퀵슬롯 (모든 필드 레벨) */
	shared_ptr<class CMonsterHud> m_pMonsterHud = { nullptr };	/* 내가 때린 몬스터 HP (화면 위) */
	shared_ptr<class CDungeonResult> m_pResult = { nullptr };	/* 던전 결과창 (몬스터가 있는 레벨만) */
	shared_ptr<class CPartyUI> m_pPartyUI = { nullptr };		/* 이름표·초대 메뉴·초대 창·파티 알림 (모든 필드 레벨) */
	shared_ptr<Engine::CScreenFade> m_pFade = { nullptr };		/* 화면 암전 (레벨·방 전환, UI 맨 위). Engine 부품 */
	bool_t m_isPortalUILocked = { false };
	bool_t m_isCleared = { false };
	f32_t m_fClearTimer = {};				/* 클리어 후 돌아가기까지 남은 시간 */
	f32_t m_fPlayTime = {};					/* 결과창 기록: 플레이 시간 (데미지·히트는 m_Combat) */

	/* 던전 방 이동: 방을 깨면 게이트가 열리고, 파티원 전원이 게이트에 서면 방장이 "다음 방" → 모두 어두워짐 → 방 교체 → 밝아짐 */
	enum class ROOM_PHASE { NONE, FADE_OUT, FADE_IN };
	ROOM_PHASE m_eRoomPhase = { ROOM_PHASE::NONE };
	uint32_t m_iNextRoom = {};
	bool_t m_isRoomCleared = { false };		/* 지금 방 몬스터를 다 잡음 (게이트 열림) */

	/* 레벨 전환 암전: 시작하면 검정에서 밝아지고, 떠날 때 어두워진 뒤 레벨을 바꾼다 (로딩 화면도 검정 → 번쩍임 없음) */
	bool_t m_isLeaving = { false };
	static constexpr f32_t BGM_FADE_TIME = { 1.f };		/* 배경음이 바뀔 때 겹쳐 바뀌는 시간 */
	static constexpr f32_t FADE_TIME = { 0.3f };			/* 레벨·방 전환 암전: 어두워지는 시간 = 밝아지는 시간 */
	static constexpr f32_t ROOM_START_SPREAD = { 20.f };	/* 새 방 시작 위치: 파티 순서대로 깊이(y)를 이만큼씩 비켜 섬 */
	static constexpr f32_t NAME_TAG_GAP = { 6.f };			/* 머리끝과 이름표 글자 아랫면 사이 */
	static constexpr f32_t CLEAR_RETURN_TIME = { 10.f };	/* 결과창을 보여 주는 최대 시간 (Enter로 먼저 닫을 수 있음) */

	f32_t m_fTimeDelta = {};
	/* 이 방의 캐릭터 목록 + 그 목록을 같이 쓰는 모듈 (판정 적용, 네트워크 동기화) */
	FIELD_ACTORS m_Actors;
	CFieldNetwork m_Network;
	CCombatResolver m_Combat;
	uint32_t m_iSelectedPlayer = {};		/* ImGui 패널이 보는 플레이어 */

	bool_t m_isSkillEnabled = { true };		/* 방 규칙: 마을 false, 던전 true (레벨 데이터 "skills", Debug 창에서 바꿀 수 있음) */
	bool_t m_isShowBoxes = { false };		/* 피격·공격 박스 표시 */
	bool_t m_isAnimSaved = { false };
	bool_t m_isActionSaved = { false };
	bool_t m_isQuickSlotSaved = { false };

private:
	HRESULT Ready_Camera();
	HRESULT Ready_Layer_BackGround(const wstring_t& strLayerTag);
	HRESULT Ready_Layer_UI(const wstring_t& strLayerTag);
	HRESULT Ready_Layer_Effect(const wstring_t& strLayerTag);
	void Update_DungeonSelect();
	void Update_PartyUI();				/* 파티 UI에 클릭할 캐릭터·이름표 알려 주기 */
	HRESULT Ready_Layer_Monster(const wstring_t& strLayerTag);
	HRESULT Ready_Layer_Player(const wstring_t& strLayerTag);
	shared_ptr<class CPlayer> Add_Player(bool_t isLocal, uint32_t iPlayerID, const float3_t& vPosition, f32_t fDir);

private:
	void Remove_DeadMonsters();
	void Check_Portals();
	void Check_DungeonEnter();			/* 서버가 보낸 던전 입장(파티장이 들어감) → 같이 이동 */
	void Check_Clear(f32_t fTimeDelta);
	void Check_RoomGate();				/* 방장: 파티원 전원이 게이트 안이면 다음 방 (안내 문구도) */
	void Start_RoomMove(uint32_t iNextRoom);
	void Update_RoomMove();				/* 받은 방 이동 처리 + 암전이 끝나는 시점에 방 교체·입력 풀기 */
	void Enter_Room(uint32_t iRoom);		/* 화면이 다 어두워진 순간: 몬스터·맵·바닥·카메라·내 위치를 새 방으로 */
	void Apply_Floor();					/* 지금 방 바닥 범위 → 이동 제한 전역 값 */
	bool_t Update_Leave();				/* 다음 레벨이 정해졌으면 암전 시작. 화면이 다 어두워졌으면 true (그때 레벨을 바꿈) */
	void Forward_CameraShake();		/* 이번 프레임에 이펙트가 요청한 흔들림을 카메라로 */

#ifdef USE_IMGUI
	/* 개발 도구 (Level_Field_Debug.cpp, Debug 구성만) */
	void Update_DebugTitle();			/* 창 제목에 상태 (자동 테스트가 읽음) */
	void Render_Panel_Debug();
	void Render_Panel_Animation();
	void Render_Panel_QuickSlot();
	void Render_Boxes();
	void Render_Panel_Map();
	void Render_MapObjectEditor();
	void Update_ObjectDrag();
	void Render_MapEditOverlay();
	void Render_ActionCancel(const shared_ptr<class CPlayer>& pPlayer);
#endif

	shared_ptr<class CPlayer> Get_SelectedPlayer() const;

public:
	static unique_ptr<CLevel_Field> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eLevel, LEVEL ePrevLevel);
};

NS_END
