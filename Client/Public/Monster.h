#pragma once

#include "Actor.h"
#include "ActionTable.h"

NS_BEGIN(Client)

/* 몬스터 AI: IDLE(생각 대기) ─생각→ WALK(다가감) ─사거리 안 + 쿨타임 끝→ ATTACK ─클립 끝→ IDLE
             시야에 대상이 없으면 생각할 때 일정 확률로 WANDER(주변 아무 지점으로 천천히 어슬렁) → IDLE
   피격 반응(경직·공중·다운)은 CActor의 CHitReaction이 맡는다. 반응 중에는 AI가 멈추고, 끝나면 IDLE부터 다시 */
class CMonster final : public CActor
{
public:
	enum class STATE { IDLE, WALK, WANDER, ATTACK, END };

	/* 생성 인자: 위치·방향만. 종류는 원본(프로토타입)이 정한다 = Prototype_GameObject_Monster_<이름> (Make_PrototypeTag) */
	typedef CActor::ACTOR_DESC MONSTER_DESC;
	static wstring_t Make_PrototypeTag(const string& strName) { return TEXT("Prototype_GameObject_Monster_") + To_Wide(strName); }

	/* 몬스터 종류별 AI 값 (Resources/Data/<이름>.json). 공격 자체(클립·히트)는 <이름>_actions.json = 플레이어와 같은 형식 */
	typedef struct tagMonsterData
	{
		int32_t iHP = { 100 };
		string strDisplayName;						/* 화면에 보이는 이름 (HP 막대). 비면 종류 이름 */
		uint32_t iHPLines = { 1 };					/* HP 막대 줄 수 (원작처럼 여러 줄을 색을 바꿔 가며 깎는다) */
		bool_t isBoss = { false };					/* 보스용 큰 HP 막대 */
		f32_t fSpeed[2] = { 100.f, 60.f };			/* 걷기 x, y 속도 px/s */
		f32_t fSight = { 700.f };					/* 이 거리 안의 플레이어만 노린다 */
		f32_t fThink[2] = { 0.4f, 0.9f };			/* 대기 후 다음 행동까지 [최소, 최대] 초 (랜덤) */
		f32_t fWalkTime[2] = { 0.8f, 1.6f };		/* 한 번 걷기 시작하면 다시 생각하기까지 */
		f32_t fAttackRange[2] = { 100.f, 18.f };	/* 공격 시작 거리: x(발밑 간 거리), y(깊이 차이) */
		f32_t fAttackCooldown[2] = { 1.f, 1.8f };	/* 공격 후 다음 공격까지 */
		/* 고를 수 있는 공격 (actions.json 이름). JSON에서 문자열이면 근접(attack_range 안),
		   객체 {"name", "range": [최소 x, 최대 x], "depth"}면 그 거리일 때만 (예: 멀리서 돌진) */
		typedef struct tagMonsterAttack
		{
			string strName;
			f32_t fMinX = {}, fMaxX = {};
			f32_t fDepth = {};
			bool_t isMelee = { true };				/* 문자열로 적은 근접 공격 */
		} MONSTER_ATTACK;
		vector<MONSTER_ATTACK> Attacks;
		f32_t fWanderChance = { 0.3f };				/* 시야에 대상이 없을 때 생각할 때마다 어슬렁거릴 확률 */
		f32_t fWanderRange[2] = { 150.f, 60.f };	/* 어슬렁 목표: 지금 위치에서 x, y 최대 거리 */
		f32_t fWanderSpeed = { 0.6f };				/* 어슬렁 속도 = 걷기 속도 × 이 값 */
		wstring_t strDeathPieces;					/* 죽을 때 터지는 파편 시트 (Sprites/common/<이름>). 비면 누운 채 사라짐 */
		uint32_t iDeathPieceCount = { 10 };
		f32_t fApproachJitter = { 50.f };			/* 멀리서 다가올 때 대상 줄에서 비껴 걷는 깊이(y) 최대값 → 휘어서 온다 */
		f32_t fEngageRange[2] = { 0.5f, 0.95f };	/* 다가가서 설 x 거리 = 사거리 x × 이 범위 랜덤 (다가갈 때마다 새로). 몬스터마다 서는 거리가 달라진다 */
		bool_t isSuperArmor = { false };			/* 경직·넉백·띄우기 무시 (CActor::m_isSuperArmor로 넘긴다) */
	} MONSTER_DATA;

private:
	CMonster(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CMonster();

public:
	/* 원본: 종류 이름 = Sprites/<이름>/, Data/<이름>.json·_actions.json·_effects.json. iLevel = 그 리소스가 로드된 레벨 */
	HRESULT Initialize_Prototype(const string& strName, uint32_t iLevel);
	virtual const ACTION_DESC* Find_Action(const string& strName) const override { return m_pActions->Find(strName); }
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;

	STATE Get_State() const { return m_eState; }

	/* 노릴 대상 목록 (레벨이 가진 플레이어 목록을 가리킨다. 레벨이 몬스터보다 오래 산다) */
	void Set_Targets(const vector<shared_ptr<CActor>>* pTargets) { m_pTargets = pTargets; }
	static void Set_AIEnabled(bool_t isEnabled) { s_isAIEnabled = isEnabled; }
	static bool_t Is_AIEnabled() { return s_isAIEnabled; }
	f32_t Get_Cooldown() const { return m_fCooldown; }
	f32_t Get_ThinkTime() const { return m_fThinkTime; }
	const string& Get_Name() const { return m_strName; }
	const MONSTER_DATA& Get_Data() const { return m_tData; }
	const wstring_t& Get_DeathPieces() const { return m_tData.strDeathPieces; }
	uint32_t Get_DeathPieceCount() const { return m_tData.iDeathPieceCount; }

	static constexpr f32_t DEATH_FADE_TIME = { 0.8f };	/* 죽고 누운 뒤 사라지는 시간 */

	/* ---- 네트워크 ----
	   방장 클라: 지금처럼 AI·피격을 계산하고 레벨이 상태를 보낸다.
	   나머지 클라: 꼭두각시(puppet) = AI·피격 반응을 돌리지 않고, 레벨이 받은 위치·애니메이션·HP·빙결을 넣는다 */
	void Set_NetID(uint8_t iID) { m_iNetID = iID; }
	uint8_t Get_NetID() const { return m_iNetID; }
	void Set_Puppet(bool_t isPuppet);			/* 방장이 바뀌면 레벨이 부른다 */
	bool_t Is_Puppet() const { return m_isPuppet; }
	void Apply_NetPose(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable);
	void Update_Puppet(f32_t fTimeDelta);		/* 레벨이 포즈를 넣은 뒤: 이펙트 진행, 클립으로 공격 동작 추정(이펙트·플레이어 피격 판정용) */
	bool_t Is_NetSeen() const { return m_isNetSeen; }
	void Set_SkipBurst() { m_isSkipBurst = true; }	/* 사라질 때 파편 없이 (늦게 들어와서 이미 죽어 있던 몬스터) */
	bool_t Is_SkipBurst() const { return m_isSkipBurst; }
	virtual bool_t Is_Hittable() const override { return m_isPuppet ? (m_isNetHittable && Is_Alive()) : __super::Is_Hittable(); }

	/* 피격 반응 예측 (꼭두각시 전용): 내가 때린 순간 방장 결과를 기다리지 않고 내 화면에서 반응을 바로 돌린다.
	   예측 중에는 방장 상태(위치·클립·HP·빙결)를 무시하고, 내 반응이 끝나고 방장 쪽 반응도 끝나면 다시 방장 상태로 부드럽게 돌아간다 */
	void Predict_Hit(const HIT_REACTION& tReaction);
	bool_t Is_Predicting() const { return m_isPredicting; }
	bool_t Is_FreezeGrace() const { return m_fFreezeGrace > 0.f; }

private:
	STATE m_eState = { STATE::IDLE };

	/* AI */
	string m_strName;					/* 몬스터 종류 (원본이 정함) */
	uint32_t m_iResourceLevel = {};		/* 시트·애니메이터·이펙트 시트 프로토타입이 있는 레벨 */
	f32_t m_fDeathFade = {};			/* 남은 사라지는 시간 (0이면 아직 안 죽음) */
	MONSTER_DATA m_tData;
	shared_ptr<const CActionTable> m_pActions;	/* 종류 원본이 읽고 복제본이 공유 */
	const vector<shared_ptr<CActor>>* m_pTargets = { nullptr };
	weak_ptr<CActor> m_pTarget;				/* 생각할 때 고른 대상. 걷는 동안은 바꾸지 않는다 (두 플레이어 사이에서 매 프레임 바뀌며 방향이 떨리던 문제) */
	static constexpr f32_t TARGET_SWITCH_MARGIN = { 60.f };	/* 다시 고를 때 다른 대상이 이만큼 더 가까워야 바꾼다 */
	f32_t m_fApproachOffsetY = {};	/* WALK: 멀리 있을 때 대상 줄에서 비끼는 깊이 (다가갈 때마다 새로 뽑음) */
	f32_t m_fEngageDistance = {};	/* WALK: 이번에 설 대상과의 x 거리 (다가갈 때마다 새로 뽑음) */
	float2_t m_vWanderGoal = {};		/* WANDER: 목표 지점 (x, y) */
	f32_t m_fThinkTime = {};		/* IDLE: 다음 생각까지 */
	f32_t m_fWalkTime = {};			/* WALK: 다시 생각하기까지 */
	f32_t m_fCooldown = {};			/* 다음 공격 가능까지 */
	static inline bool_t s_isAIEnabled = { true };	/* 디버그: 끄면 모두 제자리 (콤보 연습용) */

	/* 네트워크 */
	uint8_t m_iNetID = {};
	bool_t m_isPuppet = { false };
	bool_t m_isNetSeen = { false };			/* 방장 상태에서 한 번이라도 받았나 */
	bool_t m_isNetHittable = { true };
	bool_t m_isSkipBurst = { false };

	/* 예측 */
	bool_t m_isPredicting = { false };
	f32_t m_fPredictTime = {};				/* 예측 시작부터 */
	f32_t m_fPredictWait = {};				/* 내 반응이 끝난 뒤 방장 쪽 반응이 끝나길 기다린 시간 */
	string m_strNetClip;					/* 방장이 보낸 지금 클립 (예측 중에도 기록) */
	bool_t m_isBlendPending = { false };	/* 예측이 끝남 → 다음 방장 위치를 받으면 차이를 계산 */
	float3_t m_vBlendFrom = {};				/* 예측이 끝난 위치 */
	float3_t m_vBlendOffset = {};			/* 예측 위치 - 방장 위치 (줄어들며 0이 됨) */
	f32_t m_fBlendTime = {};
	f32_t m_fFreezeGrace = {};				/* 예측이 끝난 직후 방장의 남은 빙결로 다시 얼지 않게 */
	static constexpr f32_t PREDICT_MIN_TIME = { 0.3f };		/* 방장 결과가 도착할 시간 (왕복 + 보간 지연)보다 길게 */
	static constexpr f32_t PREDICT_MAX_WAIT = { 0.6f };		/* 방장 쪽 반응이 안 끝나도 이만큼 기다리면 돌아감 */
	static constexpr f32_t PREDICT_BLEND_TIME = { 0.2f };
	static bool_t Is_ReactionClip(const string& strClip);

private:
	virtual void On_HitReactionStart() override;
	virtual void On_HitReactionEnd() override;
	virtual void On_Death() override;
	void Change_State(STATE eState);
	void Think();
	void Update_Walk(f32_t fTimeDelta);
	void Start_Wander();
	void Update_Wander(f32_t fTimeDelta);
	bool_t Chance(f32_t fProbability);
	void Update_Attack(f32_t fTimeDelta);
	shared_ptr<CActor> Find_Target() const;
	shared_ptr<CActor> Select_Target();		/* Think에서: 지금 대상 유지 우선, 확실히 더 가까운 대상이 있을 때만 교체 */
	shared_ptr<CActor> Get_Target() const;		/* 고른 대상이 아직 유효하면 (살아 있음·맞힐 수 있음·시야 안) */
	bool_t Is_InAttackRange(const CActor& Target) const;
	bool_t Is_InAttackRange(const CActor& Target, const MONSTER_DATA::MONSTER_ATTACK& Attack) const;
	void Face(const CActor& Target);
	HRESULT Load_Data(uint32_t iLevel);		/* iLevel = 이 몬스터 리소스(시트·이펙트)가 로드된 레벨 */

private:
	HRESULT Ready_Components(uint32_t iLevel);

public:
	static unique_ptr<CMonster> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const string& strName, uint32_t iLevel);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
