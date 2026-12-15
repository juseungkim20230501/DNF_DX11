#pragma once

#include "Client_Defines.h"
#include "Level.h"
#include "FieldData.h"
#include "NetSync.h"
#include "Actor.h"
#include <deque>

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
	shared_ptr<class CHud> m_pHud = { nullptr };
	shared_ptr<class CMonsterHud> m_pMonsterHud = { nullptr };	/* 내가 때린 몬스터 HP (화면 위) */
	shared_ptr<class CDungeonResult> m_pResult = { nullptr };	/* 던전 결과창 (몬스터가 있는 레벨만) */				/* 내 HP·퀵슬롯 (모든 필드 레벨) */
	shared_ptr<class CPartyUI> m_pPartyUI = { nullptr };		/* 이름표·초대 메뉴·초대 창·파티 알림 (모든 필드 레벨) */
	bool_t m_isPortalUILocked = { false };
	bool_t m_isCleared = { false };
	f32_t m_fClearTimer = {};				/* 클리어 후 돌아가기까지 남은 시간 */
	/* 결과창 기록 (내 것만. 파티원 것은 각자 보낸 DUNGEON_RESULT로) */
	f32_t m_fPlayTime = {};
	uint32_t m_iDealtDamage = {}, m_iDealtHits = {}, m_iTakenDamage = {};
	static constexpr f32_t NAME_TAG_GAP = { 6.f };			/* 머리끝과 이름표 글자 아랫면 사이 */
	static constexpr f32_t CLEAR_RETURN_TIME = { 10.f };	/* 결과창을 보여 주는 최대 시간 (Enter로 먼저 닫을 수 있음) */

	f32_t m_fTimeDelta = {};
	/* 같은 방의 플레이어들. [m_iLocalPlayer]만 키보드를 읽는다. 나머지는 원격(네트워크로 받은 위치를 그대로 보여 줌) */
	vector<shared_ptr<class CPlayer>> m_Players;
	vector<shared_ptr<class CActor>> m_Monsters;
	vector<shared_ptr<class CActor>> m_PlayerActors;	/* 몬스터 AI가 노리는 대상 (m_Players와 같은 객체) */

	/* 판정 확인용: 맞은 액터별 피격 박스 깜빡임 남은 시간, 최근 판정 로그 */
	map<const class CActor*, f32_t> m_HitFlash;
	deque<string> m_HitLog;
	uint32_t m_iHitCount = {};
	uint32_t m_iLocalPlayer = {};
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

private: /* 네트워크 */
	void Sync_RemotePlayers();
	void Send_LocalState();
	void Sync_Monsters();				/* 방장 판단, 방장이 아니면 받은 몬스터 상태 적용 */
	void Send_MonsterState();			/* 방장: 몬스터 상태 보내기 */
	void Add_NetHitEvents(vector<CActor::HIT_EVENT>& Events);	/* 방장: 받은 HIT → 판정 결과 목록에 넣기 */
	shared_ptr<class CMonster> Find_NetMonster(uint8_t iID) const;
	bool_t m_isMonsterHost = { true };	/* 오프라인·혼자면 항상 true */
	vector<CNetSync::MONSTER_POSE> m_MonsterPoses;	/* 프레임마다 재사용 */

private:
	void Check_Hits(f32_t fTimeDelta);
	void Remove_DeadMonsters();
	void Check_Portals();
	void Check_DungeonEnter();			/* 서버가 보낸 던전 입장(파티장이 들어감) → 같이 이동 */
	void Check_Clear(f32_t fTimeDelta);
	void Forward_CameraShake();		/* 이번 프레임에 이펙트가 요청한 흔들림을 카메라로 */

#ifdef USE_IMGUI
	/* 개발 도구 (Level_Field_Debug.cpp, Debug 구성만) */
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
