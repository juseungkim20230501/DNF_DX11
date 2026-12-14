#pragma once

#include "EffectTable.h"
#include "ActionTable.h"

NS_BEGIN(Client)

/* 재생 중인 이펙트들. 캐릭터가 멤버로 가진다 (CActor에 쌓지 않고 포함).
   이펙트는 생긴 자리(월드 x, y깊이, z높이)에 남고, 동작이 바뀌어도 끝까지 재생된다 (다음 타 중에도 앞 타 검기가 사라지며 남음).
   - 투사체: 바라보는 방향으로 날아가며 수명 동안 프레임을 반복. 판정(hits)은 주인 CActor가 검사한다
   - 조합(parts): 생길 때 하위 이펙트들을 지연 시간과 함께 따로 넣는다 (부모와 독립된 인스턴스) */
class CEffectPlayer final
{
public:
	typedef struct tagInstance
	{
		const EFFECT_DESC* pDesc = { nullptr };
		float3_t vPosition = {};
		f32_t fDir = { 1.f };
		f32_t fTime = {};								/* 음수 = 아직 안 나옴 (하위 이펙트 지연) */

		/* 하위 이펙트만 */
		const EFFECT_PART* pPart = { nullptr };
		float3_t vAnchor = {};							/* 부모 위치 + 오프셋 (공전 중심) */
		f32_t fBaseDir = { 1.f };						/* 부모 방향 (반전과 무관하게 공전·오프셋 방향) */

		/* 투사체만 */
		string strProjectile;							/* 동작 표 이름 (판정 로그·네트워크) */
		const ACTION_DESC* pProjectile = { nullptr };	/* hits·속도·수명 */
		struct HIT_RECORD { uint32_t iHit; const void* pTarget; f32_t fTime; };
		vector<HIT_RECORD> HitRecords;					/* 이미 맞힌 (hit 번호, 대상, 맞힌 시각). 대상은 비교만 한다 */
		f32_t fSpeed = {};								/* 지금 속도 (닿으면 contact_speed로) */
		f32_t fLife = {};								/* 지금 수명 (닿으면 맞힌 시각 + contact_life로) */
		bool_t isContact = { false };					/* 한 번이라도 맞혔나 */

		bool_t Is_Projectile() const { return nullptr != pProjectile; }
		uint32_t Get_Step() const { return fTime > 0.f ? static_cast<uint32_t>(fTime * pDesc->fFps) : 0; }	/* 생기고 나서 지난 프레임 수 */
	} INSTANCE;

	/* 그리는 방법 */
	enum class PLAY { ONCE, LOOP, HOLD };	/* 한 번 / 반복 / 끝나면 마지막 프레임 유지 */
	typedef struct tagDrawOption
	{
		PLAY ePlay = { PLAY::ONCE };
		f32_t fAlpha = { 1.f };
		f32_t fSortOffset = {};
		f32_t fScale = { 1.f };			/* 이펙트 배율에 곱한다 */
		uint32_t iFrameOffset = {};		/* 레이어 프레임에 더한다 (같은 시트의 변형 고르기) */
	} DRAW_OPTION;

public:
	void Spawn(const EFFECT_DESC* pDesc, const float3_t& vPosition, f32_t fDir);
	void Spawn_Projectile(const EFFECT_DESC* pDesc, const string& strName, const ACTION_DESC* pProjectile, const float3_t& vPosition, f32_t fDir);
	void Update(f32_t fTimeDelta);
	void Render() const;
	void Clear() { m_Instances.clear(); }

	/* 미리보기: 인스턴스 없이 지정 시간의 모습을 바로 그린다 */
	static void Draw(const EFFECT_DESC& Desc, const float3_t& vPosition, f32_t fDir, f32_t fTime, const DRAW_OPTION& Option = {});

	/* 이번 Update에서 수명이 끝난 투사체 (주인이 end 투사체를 이어 붙이는 데 쓴다) */
	const vector<INSTANCE>& Get_EndedProjectiles() const { return m_EndedProjectiles; }

	uint32_t Get_NumInstances() const { return static_cast<uint32_t>(m_Instances.size()); }
	vector<INSTANCE>& Get_Instances() { return m_Instances; }
	const vector<INSTANCE>& Get_Instances() const { return m_Instances; }

private:
	static constexpr f32_t PROJECTILE_FADE_TIME = { 0.12f };	/* 투사체가 수명 끝에서 사라지는 시간 */

	vector<INSTANCE> m_Instances;
	vector<INSTANCE> m_EndedProjectiles;

private:
	void Spawn_Parts(const EFFECT_DESC* pDesc, const float3_t& vPosition, f32_t fDir);
	static f32_t Get_Life(const INSTANCE& Instance);
	static void Update_Orbit(INSTANCE& Instance);
};

NS_END
