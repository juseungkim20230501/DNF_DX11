#pragma once

#include "Actor.h"
#include "Player_Input.h"
#include "QuickSlot.h"
#include "ActionTable.h"
#include "EffectPlayer.h"

NS_BEGIN(Client)

/* 모든 직업 공통: 이동·대시·점프, 입력 수집, 동작(평타 콤보·스킬·백스텝) 실행과 캔슬, 쿨타임, 스킬 허용(마을/던전) 검사.
   동작의 콤보 연결·캔슬 시점은 <직업>_actions.json 데이터가 정한다. 직업 고유 기능은 파생 클래스가 훅으로 구현한다. */
class CPlayer abstract : public CActor
{
public:
	/* ACTION: 평타·스킬·백스텝 동작 중. 방향키 이동을 받지 않는다 */
	enum class STATE { IDLE, WALK, DASH, JUMP, ACTION, END };

	/* 스킬 요청 결과 (디버그·로그용) */
	enum class SKILL_RESULT { NONE, USED, EMPTY_SLOT, DISABLED, BUSY, COOLDOWN, REFUSED };

	typedef struct tagPlayerDesc : public CActor::ACTOR_DESC
	{
		uint32_t iPlayerID = {};
		bool_t isLocal = { true };		/* false: 원격 플레이어. 키보드를 읽지 않는다 (네트워크 단계에서 패킷으로 갱신) */
	} PLAYER_DESC;

protected:
	CPlayer(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CPlayer();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Priority_Update(f32_t fTimeDelta) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* 직업 이름: 데이터 파일 키(quickslot.json, <직업>_actions.json)로도 쓴다 */
	virtual const char* Get_JobName() const PURE;
	const vector<string>& Get_SkillList() const { return m_pActionTable->Get_SkillList(); }
	CActionTable& Get_ActionTable() { return *m_pActionTable; }		/* ImGui 에디터용 */
	virtual const ACTION_DESC* Find_Action(const string& strName) const override { return m_pActionTable->Find(strName); }
	/* 누르고 있는 중인 동작의 경과 시간 (차지 중이 아니면 0) */
	f32_t Get_ChargeTime() const { return m_fChargeTime; }

	/* 미리보기 중이면 지금 클립을 쓰는 동작 (박스 위치 맞추기용) */
	virtual const ACTION_DESC* Get_ShownAction() const override;
	/* 미리보기 중에는 맞지 않는다 */
	/* 원격 플레이어는 그 사람의 클라가 보낸 값 (HP는 각자 자기 PC에서만 바뀌므로 여기서는 알 수 없음) */
	virtual bool_t Is_Hittable() const override { return m_isLocal ? (!m_isPreview && __super::Is_Hittable()) : m_isNetHittable; }

public:
	uint32_t Get_PlayerID() const { return m_iPlayerID; }
	bool_t Is_Local() const { return m_isLocal; }

	/* 원격 플레이어 전용: 네트워크로 받은(보간한) 위치·방향·애니메이션을 그대로 적용한다.
	   원격은 입력·물리·상태 기계를 돌리지 않는 "꼭두각시" → 상대 화면과 같은 모습을 보여 주기만 한다 */
	void Apply_NetPose(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable);

	/* 원격 플레이어 전용: 받은 동작 시작을 건다 (이펙트·투사체·버프·슈퍼아머가 동작 데이터대로 나옴, 판정 결과는 버림) */
	void Apply_NetAction(const string& strAction, bool_t isCancel);
	/* 원격 플레이어 전용: 레벨이 포즈·동작을 넣은 뒤 부른다. 이펙트 진행 + 동작의 이펙트 생성 + 동작 끝 판단 */
	void Update_Remote(f32_t fTimeDelta);

	/* 로컬 플레이어가 이번 프레임에 시작한 동작들 (레벨이 꺼내서 네트워크로 보낸다) */
	typedef struct tagStartedAction
	{
		string	strName;
		bool_t	isCancel = false;
	} STARTED_ACTION;
	void Pop_StartedActions(vector<STARTED_ACTION>& Out) { Out.insert(Out.end(), m_StartedActions.begin(), m_StartedActions.end()); m_StartedActions.clear(); }
	STATE Get_State() const { return m_eState; }

	/* 마을에서는 끄고 던전에서는 켠다 (방 데이터가 정한다) */
	bool_t Is_SkillEnabled() const { return m_isSkillEnabled; }
	void Set_SkillEnabled(bool_t isEnabled) { m_isSkillEnabled = isEnabled; }
	/* 키 입력 막기. 막는 이유마다 따로 켜고 끈다 → 하나가 풀어도 다른 이유가 남아 있으면 계속 막힘
	   (예: 결과창이 막은 것을 방 이동 암전이 끝나며 풀어 버리는 일이 없다) */
	enum class INPUT_BLOCK : uint32_t { WINDOW = 1 << 0, RESULT = 1 << 1, ROOM_MOVE = 1 << 2, LEVEL_LEAVE = 1 << 3 };
	void Set_InputBlocked(INPUT_BLOCK eReason, bool_t isBlocked)
	{
		if (isBlocked)
			m_iInputBlock |= static_cast<uint32_t>(eReason);
		else
			m_iInputBlock &= ~static_cast<uint32_t>(eReason);
	}
	/* 던전 다음 방으로: 동작·점프·피격 반응·날아가던 이펙트(투사체)를 버리고 그 자리에 대기 자세로 선다. 버프·쿨타임·HP는 그대로 */
	void Teleport(const float3_t& vPosition, f32_t fDir);

	CQuickSlot& Get_QuickSlot() { return m_QuickSlot; }
	HRESULT Save_QuickSlot() const;

	const string& Get_LastSkillRequest() const { return m_strLastSkillRequest; }
	SKILL_RESULT Get_LastSkillResult() const { return m_eLastSkillResult; }

	/* 애니메이션 미리보기 (ImGui 조정용): 상태 전환·동작 이동·입력을 멈추고 지금 클립만 재생한다.
	   isRepeat은 미리보기에서만 반복 재생 (anim.json의 loop 값은 건드리지 않음) */
	bool_t Is_Preview() const { return m_isPreview; }
	void Set_Preview(bool_t isPreview);
	bool_t Is_PreviewRepeat() const { return m_isPreviewRepeat; }
	void Set_PreviewRepeat(bool_t isRepeat) { m_isPreviewRepeat = isRepeat; }

	/* 디버그 표시용 */
	bool_t Can_Cancel(CANCEL eCancel) const;
	bool_t Is_Buffered(ACTION eAction) const;
	f32_t Get_Cooldown(const string& strSkillID) const;

protected:
	/* ---- 직업 훅 ---- */
	/* 레이어 스프라이트·애니메이터 추가 */
	virtual HRESULT Ready_Job_Components() PURE;
	/* 스킬 시작. 기본은 동작 표에 있는 스킬을 그대로 실행. 직업 고유 조건(자원·스택 등)이 있으면 덮어쓴다 */
	virtual bool_t Use_Skill(const string& strSkillID);
	/* 동작이 시작될 때 (이펙트·고유 메커니즘) */
	virtual void On_ActionStart(const string& strName) {}
	/* 매 프레임 직업 고유 처리 */
	virtual void Update_Job(const PLAYER_INPUT& tInput, f32_t fTimeDelta) {}

protected:
	bool_t Start_Action(const string& strName, bool_t isCancel = false);
	void End_Action();
	void Reset_Motion();
	virtual void On_HitReactionStart() override;
	virtual void On_HitReactionEnd() override;
	bool_t Is_OnGround() const { return STATE::JUMP != m_eState && m_fVelocityZ == 0.f && Get_Position().z <= 0.f; }

protected:
	int32_t m_iJobMaxHP = { 1000 };						/* <직업>.json "max_hp" (원본이 읽고 복제본이 복사) */
	string m_strJumpVoice, m_strCooltimeVoice;	/* <직업>.json "sounds" jump / cooltime */
	static constexpr f32_t COOLDOWN_JITTER_TIME = { 0.15f };	/* 쿨타임 중인 스킬을 눌렀을 때 떠는 시간 */
	static constexpr f32_t WALK_SPEED_X = { 200.f };
	static constexpr f32_t DASH_SPEED_X = { 400.f };
	static constexpr f32_t SPEED_Y = { 140.f };			/* 깊이 이동은 좌우보다 느리다 */
	static constexpr f32_t JUMP_POWER = { 680.f };
	static constexpr f32_t GRAVITY = { 2000.f };
	static constexpr f32_t DOUBLE_TAP_TIME = { 0.25f };
	static constexpr f32_t INPUT_BUFFER_TIME = { 0.25f };	/* 캔슬 시점보다 이만큼 먼저 누른 입력도 인정 (선입력) */

protected:
	uint32_t m_iPlayerID = {};
	bool_t m_isLocal = { true };
	uint32_t m_iInputBlock = {};			/* INPUT_BLOCK 비트 (0 = 입력 받음) */

	STATE m_eState = { STATE::IDLE };
	f32_t m_fVelocityZ = {};
	bool_t m_isDashing = { false };

	/* 같은 방향키를 DOUBLE_TAP_TIME 안에 두 번 누르면 대시 */
	f32_t m_fTimeAcc = {};
	f32_t m_fLastTapTime[2] = { -1.f, -1.f };		/* [0] 왼쪽, [1] 오른쪽 */

	CKeyConfig m_KeyConfig;
	CQuickSlot m_QuickSlot;
	bool_t m_isSkillEnabled = { true };

	/* 동작 표: 직업 원본이 한 번 읽고 복제본(로컬·원격 플레이어)이 같이 쓴다 */
	shared_ptr<CActionTable> m_pActionTable = { make_shared<CActionTable>() };
	/* 지금 동작은 CActor::m_pAction (ACTION 상태일 때만) */
	f32_t m_fBufferedTime[ETOUI(ACTION::END)];		/* 행동별 마지막으로 눌린 시각. 쓰면 -1 */
	map<string, f32_t> m_Cooldowns;					/* 스킬 ID → 남은 시간 */
	/* 차지: 스킬을 시작한 퀵슬롯 키 (떼면 release 동작). 차지 동작이 아니면 END */
	ACTION m_eChargeKey = { ACTION::END };
	f32_t m_fChargeTime = {};

	bool_t m_isPreview = { false };

	/* 네트워크 */
	vector<STARTED_ACTION> m_StartedActions;	/* 로컬: 보낼 동작 시작 */
	bool_t m_isNetClipSeen = { false };			/* 원격: 지금 동작의 클립이 위치 패킷으로 한 번이라도 들어왔나 */
	f32_t m_fNetActionWait = {};				/* 원격: 동작을 건 뒤 클립을 기다린 시간 */
	bool_t m_isNetHittable = { true };			/* 원격: 맞을 수 있음 (죽음·기상 무적이면 false → 몬스터가 안 노림) */
	bool_t m_isPreviewRepeat = { true };

	string m_strLastSkillRequest;
	SKILL_RESULT m_eLastSkillResult = { SKILL_RESULT::NONE };

private:
	PLAYER_INPUT Gather_Input() const;
	void Buffer_Input(const PLAYER_INPUT& tInput);
	void Consume(ACTION eAction) { m_fBufferedTime[ETOUI(eAction)] = -1.f; }
	void Update_Cooldowns(f32_t fTimeDelta);
	void Update_Action(const PLAYER_INPUT& tInput);
	void Update_Charge(const PLAYER_INPUT& tInput, f32_t fTimeDelta);
	bool_t Try_Skill_From_Slots();
	void Turn_By_Input(const PLAYER_INPUT& tInput);
	void Move(const PLAYER_INPUT& tInput, f32_t fTimeDelta);
	void Move_By_Action(f32_t fTimeDelta);
	void Update_Physics(f32_t fTimeDelta);
	void Update_Animation();
	virtual void Render_Effects() const override;	/* 미리보기면 클립 시간으로 바로 그림 */
	void Render_PreviewEffects() const;
};

NS_END
