#pragma once

#include "Client_Defines.h"
#include "GameObject.h"
#include "EffectTable.h"

NS_BEGIN(Client)

/* 피격 이펙트 (맞은 자리에 뜨는 베기 자국·타격 불꽃). 데미지 숫자처럼 레벨마다 하나 만들어 두고 맞을 때마다 Add로 넣는다.
   그림은 원작 공용 피격 이펙트(sprite_common_hiteffect)를 Resources/Data/hit_effects.json 표로 읽는다.
   - 어떤 이펙트를 띄울지는 hit 데이터의 "hit_fx" (없으면 기본 = 작은 베기 + 작은 타격)
   - 이름 끝에 번호가 없고 표에 그 이름이 없으면 이름1, 이름2 … 중 하나를 랜덤으로 (베기 방향 3종)
   - 맞은 쪽 피격 박스 가운데 근처(조금씩 랜덤)에, 맞은 쪽보다 살짝 앞에 그린다. 히트스톱과 상관없이 재생 */
class CHitEffect final : public CGameObject
{
public:
	/* 로더가 같은 값으로 시트 프로토타입을 등록한다 */
	static inline const wstring_t HIT_EFFECT_DATA = TEXT("../Resources/Data/hit_effects.json");
	static inline const wstring_t HIT_EFFECT_SPRITES = TEXT("../Resources/Sprites/common/");
	static constexpr const char* HIT_EFFECT_OWNER = "hit";

	typedef struct tagHitEffectDesc : public CGameObject::GAMEOBJECT_DESC
	{
	} HITEFFECT_DESC;

private:
	typedef struct tagInstance
	{
		const EFFECT_DESC* pDesc = { nullptr };
		float3_t vPosition = {};
		f32_t fDir = { 1.f };
		f32_t fTime = {};
		f32_t fScale = { 1.f };
	} INSTANCE;

private:
	CHitEffect(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CHitEffect();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual void Late_Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* HitBox: 맞은 쪽 피격 박스(월드), fDir: 때린 방향(베기 자국 좌우), FxNames: hit 데이터의 hit_fx (비면 기본) */
	void Add(const BOX3& HitBox, f32_t fDir, const vector<string>& FxNames);

private:
	shared_ptr<CEffectTable> m_pTable = { nullptr };	/* 프로토타입이 읽고 복제본과 공유 */
	vector<INSTANCE> m_Instances;

private:
	const EFFECT_DESC* Pick(const string& strName);

public:
	static unique_ptr<CHitEffect> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
