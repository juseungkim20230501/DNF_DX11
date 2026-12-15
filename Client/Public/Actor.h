#pragma once

#include "Client_Defines.h"
#include "GameObject.h"
#include "ActionTable.h"
#include "HitReaction.h"
#include "EffectPlayer.h"
#include "Packet.h"		/* NET_BUFF (원격 캐릭터 버프 상태) */
#include "JsonUtil.h"

NS_BEGIN(Engine)
class CSpriteSheet;
class CAnimator;
NS_END

NS_BEGIN(Client)

/* 플레이어·몬스터 공통: 레이어 스프라이트 + 애니메이터 + 2.5D 위치 + 그림자
   + 공격 판정(지금 동작의 hit → 공격 박스 → 대상 피격 박스) + 피격 반응(CHitReaction을 멤버로 가짐).
   공격 데이터(<이름>_actions.json)는 플레이어·몬스터가 같은 형식을 쓴다 */
class CActor abstract : public CGameObject
{
public:
	typedef struct tagActorDesc : public CGameObject::GAMEOBJECT_DESC
	{
		float3_t vPosition = {};
		f32_t fDir = { 1.f };
	} ACTOR_DESC;

	/* 피격 박스: 몸이 차지하는 공간. 발밑 기준 크기로 정의하고, 월드 박스는 매 프레임 위치로 계산한다 */
	typedef struct tagHurtBoxDesc
	{
		f32_t fWidth = { 50.f };		/* x 좌우 폭 (몸 중심 기준 절반씩) */
		f32_t fDepth = { 20.f };		/* y 깊이 두께 (발밑 y 기준 앞뒤 절반씩) */
		f32_t fHeight = { 100.f };		/* z 키 (현재 높이부터 위로) */
		f32_t fOffsetX = {};			/* 발밑 → 몸 중심 좌우 거리 (바라보는 방향으로 뒤집힘) */
	} HURTBOX_DESC;

	/* 판정 결과 하나. 피격 반응, 네트워크(공격한 클라가 서버로 보냄)에 그대로 쓴다 */
	typedef struct tagHitEvent
	{
		CActor* pAttacker = { nullptr };
		CActor* pTarget = { nullptr };
		string strAction;
		uint32_t iHit = {};				/* 동작 안 hit 번호 */
		uint32_t iFrame = {};			/* 맞은 클립 안 프레임 */
		f32_t fStun = {};
		f32_t fHitStop = {};
		f32_t fPush = {};
		f32_t fLaunch = {};
		int32_t iDamage = {};
		f32_t fDir = { 1.f };			/* 넉백 방향 = 때린 것(캐릭터·투사체)이 바라보던 방향 */
		bool_t isProjectile = { false };	/* 투사체에 맞음: 쏜 캐릭터는 히트스톱하지 않는다 */
		const HIT_DESC* pHit = { nullptr };	/* 원본 hit 데이터 (빙결 등 추가 효과) */
	} HIT_EVENT;

protected:
	CActor(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CActor();

public:
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Late_Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	shared_ptr<CAnimator> Get_Animator() const { return m_pAnimatorCom; }
	uint32_t Get_NumFrames() const;
	f32_t Get_Dir() const { return m_fDir; }
	void Set_Dir(f32_t fDir) { m_fDir = fDir; }

	/* x = 좌우, y = 바닥 깊이(화면 위아래), z = 점프 높이 */
	float3_t Get_Position() const;
	void Set_Position(const float3_t& vPosition);

	/* 몸이 그려지는 발밑(z 반영). 정수 픽셀로 맞춰야 점 샘플링에서 떨림이 없다 */
	float2_t Get_FootScreenPos() const;

	/* 피격 박스 (월드 x, y깊이, z높이) */
	BOX3 Get_HurtBox() const;
	/* 머리 위 기준점 (월드 x, 화면 y = 발밑 y - 높이 z - 머리 높이). 이름표 등 머리 위에 붙는 것.
	   머리 높이·앞쪽 위치는 m_tHead (안 정하면 피격 박스 키·오프셋) */
	float2_t Get_HeadTop() const;
	HURTBOX_DESC& Get_HurtBoxDesc() { return m_tHurtBox; }

	/* 히트스톱: 액터별 타이머. 게임 전체가 아니라 때린 쪽·맞은 쪽만 멈춘다 (다른 캐릭터·원격 플레이어는 그대로) */
	void Apply_HitStop(f32_t fTime) { m_fHitStop = max(m_fHitStop, fTime); }
	bool_t Is_HitStopped() const { return m_fHitStop > 0.f; }

	/* 떨림(jitter): 그리기 위치만 좌우로 2px씩 (피격 박스·위치는 그대로. 카메라 흔들림 shake와 다름). 슈퍼아머 아닌 피격, 쿨타임 스킬 입력 거절에 쓴다 */
	void Start_Jitter(f32_t fTime) { m_fJitterTime = max(m_fJitterTime, fTime); }
	/* 캔슬 잔상: 지금 자세(모든 파츠)를 그 자리에 흰 실루엣으로 남겨 서서히 사라지게 한다. 동작을 바꾸기 직전에 부른다 */
	void Start_CancelGhost();

	/* 맞음: HP 감소 + 히트스톱 → (슈퍼아머가 아니거나 막타면) 떨림 + 때린 쪽 바라보기 + 지금 동작 끊기 + 피격 반응 */
	void Take_Hit(const HIT_REACTION& tReaction);
	/* false면 판정에서 빠진다. 기본 = 죽었거나 기상 무적 */
	virtual bool_t Is_Hittable() const { return Is_Alive() && !m_HitReaction.Is_Invincible(); }

	/* HP: 플레이어·몬스터 공통 */
	int32_t Get_HP() const { return m_iHP; }
	int32_t Get_MaxHP() const { return m_iMaxHP; }
	bool_t Is_Alive() const { return m_iHP > 0; }
	void Set_MaxHP(int32_t iMaxHP) { m_iMaxHP = m_iHP = max(1, iMaxHP); }
	/* HP를 채우고 그 자리에서 일어선다 (디버그·부활) */
	void Revive();
	const CHitReaction& Get_HitReaction() const { return m_HitReaction; }
	/* 지금 슈퍼아머인가 = 항상 슈퍼아머(몬스터 종류·디버그) 또는 지금 동작이 슈퍼아머 */
	/* 버프: 동작 데이터 "buff"가 건다. 남은 시간이 0이 되면 사라진다 */
	typedef struct tagBuff
	{
		string strName;
		string strAction;				/* 이 버프를 건 동작 (네트워크로 버프 상태를 보낼 때 이 이름을 보냄) */
		f32_t fTime = {};
		uint32_t iStacks = { 1 };
		uint32_t iMax = { 1 };
		const EFFECT_DESC* pIcon = { nullptr };
		f32_t fGrow = {};				/* 문양이 늘어나는 간격 */
		f32_t fGrowTimer = {};
		uint32_t iIconStep = { 1 };
	} BUFF;
	const BUFF* Find_Buff(const string& strName) const;
	const vector<BUFF>& Get_Buffs() const { return m_Buffs; }
	/* 원격 캐릭터 전용: 받은 버프 상태로 맞춘다 (없던 버프는 만들고, 목록에 없는 버프는 지움). 개수는 받은 값을 그대로 씀 */
	void Apply_NetBuffs(const NET_BUFF* pBuffs, uint32_t iCount);

	bool_t Is_Frozen() const { return m_fFreezeTime > 0.f; }
	f32_t Get_FreezeTime() const { return m_fFreezeTime; }
	f32_t Get_BlackoutTime() const { return m_fBlackoutTime; }
	const string& Get_FreezeEffect() const { return m_strFreezeEffect; }

	/* 네트워크 꼭두각시 전용: 방장이 계산한 HP·빙결·검은 실루엣을 그대로 넣는다.
	   빙결이 새로 생기면 얼음이 나타나고, 빙결이 0이 되면 깨지는 이펙트를 남긴다 (방장 화면과 같은 연출) */
	void Apply_NetStatus(int32_t iHP, f32_t fFreeze, f32_t fBlackout, const struct tagEffectDesc* pBack, const struct tagEffectDesc* pFront,
		const struct tagEffectDesc* pBreak, const string& strFreezeEffect);
	bool_t Is_SuperArmor() const { return m_isSuperArmor || (m_pAction && m_pAction->isSuperArmor); }
	/* 항상 슈퍼아머 (동작과 무관) */
	bool_t Is_AlwaysSuperArmor() const { return m_isSuperArmor; }
	void Set_SuperArmor(bool_t isSuperArmor) { m_isSuperArmor = isSuperArmor; }
	/* 슈퍼아머 외곽선의 지금 색 (노랑 ↔ 빨강) */
	float4_t Get_SuperArmorColor() const;

	/* ---- 공격 판정 ---- */
	/* 판정에 쓰는 지금 동작 (동작 중이 아니면 nullptr) */
	const ACTION_DESC* Get_Action() const { return m_pAction; }
	const string& Get_ActionName() const { return m_strAction; }
	/* 박스 표시용: 기본 = 지금 동작. 플레이어 미리보기는 지금 클립을 쓰는 동작 */
	virtual const ACTION_DESC* Get_ShownAction() const { return m_pAction; }
	/* 공격 박스: hit 데이터 → 지금 위치·방향의 월드 박스 */
	BOX3 Make_HitBox(const HIT_DESC& Hit) const { return Make_HitBox(Hit, Get_Position(), m_fDir); }
	/* 기준 위치·방향을 직접 주는 판 (투사체) */
	static BOX3 Make_HitBox(const HIT_DESC& Hit, const float3_t& vPosition, f32_t fDir);
	/* 공격 범위가 대상 박스와 겹치는가 (hit 모양에 따라 상자 또는 상자에 꼭 맞는 타원 기둥) */
	static bool_t Hit_Intersects(const HIT_DESC& Hit, const BOX3& AttackBox, const BOX3& Target);
	/* 동작 표에서 찾기 (투사체 항목). 동작 표가 없는 액터는 nullptr */
	virtual const ACTION_DESC* Find_Action(const string& strName) const { return nullptr; }
	/* 재생 중인 이펙트·투사체 (박스 표시용) */
	const CEffectPlayer& Get_EffectPlayer() const { return m_Effects; }
	/* 지금 프레임에 켜진 hit인가 */
	bool_t Is_HitActive(const HIT_DESC& Hit) const;
	/* 켜진 공격 박스와 대상들의 피격 박스를 검사해서 새로 맞은 것만 Out에 넣는다.
	   같은 hit은 대상당 1회 (동작이 시작될 때 기록을 비운다). 다단히트는 hit을 여러 개 둔다 */
	void Check_Hits(const vector<shared_ptr<CActor>>& Targets, vector<HIT_EVENT>& Out);
private:
	void Check_ProjectileHits(const vector<shared_ptr<CActor>>& Targets, vector<HIT_EVENT>& Out);
public:

	/* ---- 소리 (sounds.json 태그). 캐릭터 종류 데이터의 "sounds" ---- */
	typedef struct tagActorSounds
	{
		string strHit;		/* 이 캐릭터가 때렸을 때 기본 소리 (hit 데이터 hit_sound가 없으면) */
		string strHurt;		/* 맞았을 때 목소리 */
		string strDie;		/* 쓰러질 때 목소리 */
		void Read(const json_t& Json);	/* {"hit", "hurt", "die"} */
	} ACTOR_SOUNDS;
	const string& Get_HitSound() const { return m_tSounds.strHit; }
	/* 내 위치에서 소리 (화면 좌우 팬) */
	void Play_SoundHere(const string& strTag, f32_t fVolume = 1.f) const;

	/* ---- 이펙트 (동작 데이터의 effects → 지정 프레임에 생성) ---- */
	CEffectTable& Get_EffectTable() { return *m_pEffectTable; }		/* ImGui 에디터용 */
	uint32_t Get_NumEffects() const { return m_Effects.Get_NumInstances(); }
	/* 이번 프레임에 생긴 이펙트가 요청한 카메라 흔들림 (레벨이 가져가면 비운다). 없으면 false */
	bool_t Pop_CameraShake(f32_t& fStrength, f32_t& fTime);

protected:
	vector<shared_ptr<CSpriteSheet>> m_SpriteComs;		/* 그리는 순서 = 뒤에서 앞으로 */
	uint32_t m_iShadowLayer = {};						/* 그림자로 쓸 레이어 (몸) */
	shared_ptr<CAnimator> m_pAnimatorCom = { nullptr };
	f32_t m_fDir = { 1.f };								/* 1: 오른쪽, -1: 왼쪽 */
	HURTBOX_DESC m_tHurtBox;							/* 파생 클래스가 Ready 단계에서 크기를 정한다 */
	/* 그림 기준 머리 위치: fForward = 바라보는 쪽으로 얼굴 가운데까지, fHeight = 가장 높은 머리끝 (모든 기본 모션 중).
	   피격 박스는 판정용이라 그림보다 낮게 잡혀 있다 → 머리 위에 붙는 UI는 이 값을 쓴다. fHeight 0 = 피격 박스 사용 */
	struct HEAD_DESC { f32_t fForward = 0.f; f32_t fHeight = 0.f; } m_tHead;
	f32_t m_fHitStop = {};								/* 남은 히트스톱 시간 */
	f32_t m_fJitterTime = {};							/* 남은 떨림 시간 (Start_Jitter) */
	struct CANCEL_GHOST
	{
		uint32_t iFrame = {};
		float2_t vPivot = {};
		float2_t vFootPos = {};
		f32_t fDir = { 1.f };
		f32_t fSortY = {};
		f32_t fTime = { -1.f };						/* 음수 = 없음 */
	} m_tCancelGhost;
	static constexpr f32_t CANCEL_GHOST_TIME = { 0.3f };	/* 사라지는 시간 */
	static constexpr f32_t CANCEL_GHOST_ALPHA = { 0.85f };	/* 처음 불투명도 */
	bool_t m_isSuperArmor = { false };					/* 항상 슈퍼아머: 맞아도 경직·넉백·띄우기 없음 (히트스톱·데미지만). 막타는 예외. 켜져 있으면 외곽선 */
	/* 슈퍼아머가 생기는 순간: 외곽선 색으로 채운 실루엣이 SUPERARMOR_GAIN_SCALE배에서 1배로 줄어들며 몸 뒤로 들어간다 */
	static constexpr f32_t SUPERARMOR_GAIN_SCALE = { 1.3f };
	static constexpr f32_t SUPERARMOR_GAIN_TIME = { 0.25f };
	/* 빙결: 이 시간 동안 히트스톱처럼 모든 것이 멈추고(맞아도 반응은 풀린 뒤에), 얼음 덩어리(뒤판 → 몸 → 앞판)에 갇힌다.
	   얼음은 가장 큰 덩어리 한 장을 피격 박스에 맞춰 줄여 그린다. 풀리면 깨지는 이펙트를 자기 이펙트 목록에 남긴다.
	   이펙트 데이터는 때린 쪽 이펙트 표 것을 가리킨다 (플레이어 = 레벨 동안 살아 있음) */
	f32_t m_fFreezeTime = {};
	f32_t m_fFreezeElapsed = {};
	const EFFECT_DESC* m_pFreezeBack = { nullptr };
	const EFFECT_DESC* m_pFreezeFront = { nullptr };
	const EFFECT_DESC* m_pFreezeBreak = { nullptr };
	string m_strFreezeEffect;
	f32_t m_fBlackoutTime = {};			/* 남은 검은 실루엣 시간 */
	f32_t m_fFreezeFrontDelay = {};		/* 앞판이 나타나기 시작하는 시각 (빙결 후) */
	static constexpr f32_t FREEZE_FRONT_FADE_TIME = { 0.4f };
	void Draw_FreezeLayer(const EFFECT_DESC* pDesc, f32_t fSortOffset, f32_t fAlpha) const;
	f32_t Get_FreezeScale() const;			/* 얼음 덩어리 배율 (피격 박스에 맞춤) */
	EFFECT_DESC m_FreezeBreakDesc;			/* 깨지는 이펙트를 배율에 맞춘 사본 */
	static constexpr f32_t FREEZE_IMAGE_WIDTH = { 165.f }, FREEZE_IMAGE_HEIGHT = { 195.f };	/* freeze.img 가장 큰 덩어리 */
	static constexpr f32_t FREEZE_FIT_WIDTH = { 1.5f }, FREEZE_FIT_HEIGHT = { 1.18f };		/* 피격 박스 대비 (타우 캡틴에서 맞춘 비율) */
	void Break_Freeze();					/* 빙결을 풀고 깨지는 이펙트를 남긴다 */
	vector<BUFF> m_Buffs;
	f32_t m_fBuffTime = {};					/* 문양 공전 각도용 시간 */
	static constexpr f32_t BUFF_ICON_ORBIT_X = { 40.f }, BUFF_ICON_ORBIT_Y = { 12.f }, BUFF_ICON_SPEED = { 120.f }, BUFF_ICON_HEIGHT = { 40.f };
	void Render_BuffIcons() const;
	bool_t m_wasSuperArmor = { false };					/* 지난 프레임에 슈퍼아머였나 (생긴 순간 감지) */
	f32_t m_fSuperArmorGainTime = { SUPERARMOR_GAIN_TIME };	/* 생기고 나서 지난 시간 (GAIN_TIME 이상이면 연출 끝) */
	static constexpr uint32_t OUTLINE_WIDTH = { 2 };		/* 외곽선 두께 px. 여기 한 곳에서만 정한다 (fExpand로 넓힌 양이 그대로 셰이더 g_iOutlineWidth로 넘어감) */
	static constexpr f32_t OUTLINE_HALF_PERIOD = { 1.f };	/* 노랑 → 빨강까지 걸리는 시간 (초) */
	f32_t m_fOutlineTime = {};
	int32_t m_iHP = { 1 };
	int32_t m_iMaxHP = { 1 };
	bool_t m_isDeathNotified = { false };				/* On_Death를 이미 불렀나 */
	f32_t m_fAlpha = { 1.f };							/* 그리기 불투명도 (사라지는 연출) */
	CHitReaction m_HitReaction;

	/* 지금 동작 (공격·스킬·백스텝). 파생 클래스가 Set_Action / Clear_Action으로 바꾼다 */
	const ACTION_DESC* m_pAction = { nullptr };
	string m_strAction;
	vector<pair<uint32_t, const CActor*>> m_HitRecords;	/* 이번 동작에서 이미 맞힌 (hit 번호, 대상). 비교용으로만 쓰고 역참조하지 않는다 */

	/* 이펙트: 표(데이터·시트)와 재생 중인 것들. 생긴 자리에 남아 동작이 끊겨도 끝까지 재생.
	   표는 원본(프로토타입)이 한 번 읽고 복제본이 같이 쓴다 (같은 직업·몬스터 종류끼리 공유, 에디터 수정도 모두에게 반영) */
	shared_ptr<CEffectTable> m_pEffectTable = { make_shared<CEffectTable>() };
	CEffectPlayer m_Effects;
	vector<bool_t> m_EffectSpawned;						/* 지금 동작의 이펙트별로 이미 만들었는가 */
	vector<bool_t> m_ProjectileSpawned;					/* 지금 동작의 투사체별로 이미 쐈는가 */
	vector<bool_t> m_SoundSpawned;						/* 지금 동작의 소리별로 이미 냈는가 */
	ACTOR_SOUNDS m_tSounds;								/* 원본이 데이터에서 읽고 복제본이 복사해 씀 */
	f32_t m_fVoiceTime = {};							/* 목소리 사이 최소 간격 (연타에 맞을 때 목소리가 겹쳐 시끄럽지 않게) */
	static constexpr f32_t VOICE_INTERVAL = { 0.45f };
	/* 목소리: 간격 안이면 무시 (쓰러지는 목소리는 항상) */
	void Play_Voice(const string& strTag, bool_t isForce = false);
	f32_t m_fShakeStrength = {}, m_fShakeTime = {};		/* 레벨이 가져갈 카메라 흔들림 요청 */

protected:
	/* Update 맨 앞에서 부른다. 멈춰 있으면 시간을 줄이고 true (이번 프레임 시뮬레이션 건너뜀) */
	bool_t Update_HitStop(f32_t fTimeDelta);
	/* 히트스톱 다음에 부른다. 피격 반응 중이면 true (이번 프레임 자기 행동 건너뜀). 끝나는 프레임에 On_HitReactionEnd */
	bool_t Update_HitReaction(f32_t fTimeDelta);

	void Set_Action(const string& strName, const ACTION_DESC* pDesc);	/* 새 동작 = 맞힌 기록도 비운다 */
	void Clear_Action();

	/* Resources/Data/<이름>_effects.json (없으면 이펙트 없이 동작) */
	/* 원본(Initialize_Prototype)에서 한 번: 표를 새로 읽는다. 시트는 로더가 iSheetLevel에 등록한 프로토타입을 복제
	   (플레이어 = STATIC, 몬스터 = 나오는 레벨). 파일이 없으면 빈 표 */
	void Load_Effects(const string& strName, uint32_t iSheetLevel);
	/* 애니메이터 Update 다음에 부른다: 지금 동작의 effects 중 프레임에 도달한 것을 만든다 */
	void Spawn_ActionEffects();
	/* Render 끝에서 부른다. 몸 다음에 넣으므로 같은 깊이면 이펙트가 앞 (플레이어 미리보기는 덮어씀) */
	virtual void Render_Effects() const { m_Effects.Render(); }

	/* 피격 반응 훅: 시작 = 자기 행동 정리 (동작은 이미 끊김), 끝 = 다음 상태로 */
	virtual void On_HitReactionStart() {}
	virtual void On_HitReactionEnd() {}
	/* 막타 후 다운이 끝나 DEAD가 된 프레임에 한 번 (몬스터 = 사라지기, 플레이어 = 누워 있기) */
	virtual void On_Death() {}

protected:
	HRESULT Add_SpriteLayer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, const wstring_t& strComponentTag);
	HRESULT Add_Animator(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag);

public:
	virtual shared_ptr<CPrototype> Clone(void* pArg) PURE;
};

NS_END
