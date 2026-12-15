#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

/* 지금 동작을 끊고 들어올 수 있는 동작의 종류 */
enum class CANCEL : uint32_t { COMBO, SKILL, BACKSTEP, END };
static const char* const CANCEL_NAMES[ETOUI(CANCEL::END)] = { "combo", "skill", "backstep" };	/* JSON 키 */

/* 공격 범위 모양. ELLIPSE = x·depth로 만든 상자에 꼭 맞는 타원 기둥 (바닥에 퍼지는 충격파처럼 보이는 모양 그대로 판정) */
enum class HIT_SHAPE : uint32_t { BOX, ELLIPSE };

/* 공격 박스 하나. 발밑 기준, 오른쪽을 볼 때의 값 (왼쪽을 보면 x를 뒤집는다) */
typedef struct tagHitDesc
{
	int32_t iFrameFrom = {};		/* 클립 안 프레임 구간 [from, to] 동안 켜짐 */
	int32_t iFrameTo = {};
	f32_t fX[2] = { 0.f, 100.f };	/* 앞쪽 거리 [가까운 쪽, 먼 쪽] */
	f32_t fZ[2] = { 0.f, 100.f };	/* 발밑 높이 기준 [아래, 위] */
	f32_t fDepth = { 30.f };		/* y 깊이 두께 (발밑 y 기준 앞뒤 절반씩) */
	f32_t fStun = { 0.25f };		/* 맞은 쪽 경직 시간 */
	f32_t fHitStop = { 0.05f };		/* 때린 쪽·맞은 쪽 같이 멈추는 시간 (60fps 3프레임) */
	f32_t fPush = {};				/* 넉백 처음 속도 px/s. 밀리는 거리 = push² / (2 × 마찰) */
	f32_t fLaunch = {};				/* 띄우기 처음 z 속도 px/s. 0 = 안 띄움 (공중에 뜬 대상은 0이어도 살짝 다시 띄움) */
	int32_t iDamage = {};			/* 데미지 (HP에서 뺀다) */
	HIT_SHAPE eShape = { HIT_SHAPE::BOX };
	f32_t fFreeze = {};				/* 빙결 시간 (0 = 없음): 맞은 쪽이 이만큼 완전히 멈춘다 */
	f32_t fHold = {};				/* 붙잡기 시간 (0 = 없음): 맞은 쪽을 공중 hold_height에 피격 자세로 띄워 고정. launch 있는 hit을 맞으면 풀리며 날아간다 */
	f32_t fHoldHeight = { 80.f };
	bool_t isSuperHold = { false };	/* 슈퍼아머를 무시하고 반응시킨다 (부동명왕진) */
	string strFreezeEffect;			/* 빙결 이펙트 이름 X (때린 쪽 이펙트 표의 X_back 뒤판, X_front 앞판, X_break 풀릴 때) */
	f32_t fBlackout = {};			/* 맞은 쪽을 이 시간 동안 검은 실루엣으로 그린다 (불·얼음 속성 타격) */
	f32_t fInterval = {};			/* 투사체 다단히트: 같은 대상을 이 간격(초)마다 다시 맞힌다 (0 = 한 번) */
	vector<string> HitFx;			/* 맞은 자리에 뜨는 피격 이펙트 (hit_effects.json 이름. 끝 번호 없이 쓰면 이름1·2·3 중 랜덤).
									   비어 있으면 기본(작은 베기 + 작은 타격), "none"이면 없음 */
	string strHitSound;				/* 맞힌 소리 (sounds.json 태그). 비어 있으면 때린 캐릭터의 기본 소리, "none"이면 없음 */
} HIT_DESC;

/* 동작 중 이펙트 하나: 클립 안 iFrame에 도달하면 이펙트(<직업>_effects.json 이름)를 그 자리에 만든다 */
typedef struct tagEffectRef
{
	string strName;
	int32_t iFrame = {};
	f32_t fDelay = {};				/* 그 프레임이 시작되고 몇 초 뒤 (hold로 오래 머무는 프레임 안에서 시점 나누기) */
	string strBuff;					/* 이 버프가 걸려 있을 때만 나간다 (파동각인 추가 검기) */
} EFFECT_REF;

/* 동작이 거는 버프: 이름, 지속 시간, 머리 위에 공전하는 문양 이펙트, 문양 최대 개수 */
typedef struct tagBuffDesc
{
	string strName;					/* 비어 있으면 버프 없음 */
	f32_t fTime = {};
	string strIcon;					/* 이펙트 표 이름. 문양 i는 레이어 프레임 + i × iconStep */
	uint32_t iIconStep = { 1 };		/* 원작 파동각인 font.img = 문양 5종 × 5프레임 (0~1 원래 색, 2~3 빨강, 4 전환) → 5 */
	uint32_t iMax = { 1 };
	f32_t fGrow = {};				/* 이 간격(초)마다 문양이 하나씩 늘어난다 (0 = 안 늘어남) */
} BUFF_DESC;

/* 투사체: 동작이 쏘는, 혼자 날아가며 때리는 이펙트. 동작 표에 "projectile" 항목이 있는 것이 투사체 (hits는 일반 동작과 같은 형식,
   frames는 투사체가 생기고 나서 지난 이펙트 프레임 수). 쏜 동작이 끊겨도 계속 날아간다 */
typedef struct tagProjectileDesc
{
	string strEffect;				/* 그림 (<직업>_effects.json 이름). 비어 있으면 투사체 아님 */
	f32_t fSpeed = {};				/* 바라보는 방향 px/s */
	f32_t fLife = { 1.f };			/* 초. 이펙트 프레임은 이 시간 동안 반복 */
	f32_t fContactSpeed = { -1.f };	/* 처음 맞히면 이 속도로 바뀜 (음수 = 그대로). 귀문반: 닿으면 느려짐 */
	f32_t fContactLife = { -1.f };	/* 처음 맞힌 뒤 남은 수명 (음수 = 그대로) */
	string strEnd;					/* 수명이 끝나면 그 자리에 이어서 생기는 투사체 (동작 표 이름. 폭발 판정) */
} PROJECTILE_DESC;

/* 평타·스킬·백스텝 한 동작의 데이터 (<직업>_actions.json 한 항목) */
typedef struct tagActionDesc
{
	string strClip;					/* anim.json 클립 이름 */
	string strNext;					/* 콤보 다음 동작 (평타만. 비어 있으면 콤보 끝) */
	BUFF_DESC tBuff;				/* 시작할 때 거는 버프 */
	string strThen;					/* 클립이 끝나면 이어서 시작할 동작 (여러 단계 스킬. 비어 있으면 동작 끝) */
	bool_t isSkill = { false };		/* 퀵슬롯에 올릴 수 있는 스킬인가 */
	bool_t isAir = { false };		/* 공중 동작 (공중베기): 점프 물리·좌우 이동 유지, 착지하면 프레임과 상관없이 끝, 공중에서 클립이 끝나면 다시 점프 상태 */
	f32_t fCooldown = {};			/* 초 */
	int32_t iIcon = { -1 };			/* 스킬 아이콘 프레임 (ui/skillicon_<계열>, 원작 skillicon.img 번호). -1 = 없음 */
	f32_t fMoveSpeed = {};			/* 바라보는 방향 이동 속도 px/s (뒤로는 음수) */
	f32_t fJumpPower = {};			/* 시작할 때 z 속도 (백스텝 도약) */
	bool_t isSuperArmor = { false };	/* 이 동작 중에는 슈퍼아머 (맞아도 끊기지 않음) */

	/* 클립 안 몇 번째 프레임(0부터)부터 그 종류로 캔슬할 수 있는가. -1 = 불가 */
	int32_t iCancelFrom[ETOUI(CANCEL::END)] = { -1, -1, -1 };

	/* 공격 박스 목록. 다단히트 = 여러 개 (판정은 hit 하나당 같은 대상 1회) */
	vector<HIT_DESC> Hits;

	/* 이펙트 목록 */
	vector<EFFECT_REF> Effects;
	/* 쏘는 투사체 목록 (name = 동작 표의 투사체 항목 이름) */
	vector<EFFECT_REF> Projectiles;
	/* 소리 목록 (name = sounds.json 태그, 이펙트와 같은 시점 규칙). 휘두르는 소리·기합 */
	vector<EFFECT_REF> Sounds;
	/* 이 항목 자체가 투사체일 때 */
	PROJECTILE_DESC tProjectile;

	/* 누르고 있기(차지): 이 동작을 시작한 키를 떼거나 fChargeMax초가 지나면 strChargeRelease 동작으로 넘어간다 */
	string strChargeRelease;
	f32_t fChargeMax = {};
} ACTION_DESC;

/* 직업 하나의 동작 표. 콤보 연결·캔슬 규칙을 코드가 아니라 데이터로 둔다 */
class CActionTable final
{
public:
	HRESULT Load(const tchar_t* pFilePath);
	HRESULT Save() const;		/* 읽었던 파일에 다시 쓴다 (ImGui에서 캔슬 프레임 수정 후) */

	const ACTION_DESC* Find(const string& strName) const;
	const vector<string>& Get_SkillList() const { return m_SkillList; }

	/* 에디터용: 값을 직접 고친다. map이라 고쳐도 다른 항목의 주소는 그대로 (실행 중인 동작 포인터 안전) */
	map<string, ACTION_DESC>& Get_Actions() { return m_Actions; }
	const map<string, ACTION_DESC>& Get_Actions() const { return m_Actions; }

private:
	wstring_t m_strFilePath;
	map<string, ACTION_DESC> m_Actions;
	vector<string> m_SkillList;
};

NS_END
