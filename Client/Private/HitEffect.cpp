#include "HitEffect.h"

#include "GameInstance.h"
#include "EffectPlayer.h"

namespace
{
	const vector<string> DEFAULT_FX = { "slash_s", "knock_s" };
	constexpr f32_t JITTER_X = 12.f;		/* 피격 박스 가운데에서 좌우로 ± */
	constexpr f32_t JITTER_Z = 15.f;		/* 위아래로 ± */
	constexpr f32_t HEIGHT_RATIO = 0.55f;	/* 피격 박스 높이의 이 비율 지점 (몸통) */
	constexpr f32_t SORT_FRONT = 2.f;		/* 맞은 쪽보다 앞에 그린다 (깊이 정렬 y 보정) */
}

CHitEffect::CHitEffect(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CHitEffect::~CHitEffect()
{
}

HRESULT CHitEffect::Initialize_Prototype()
{
	/* 시트는 로더가 STATIC 프로토타입으로 등록해 둔 것(Ready_SheetPrototypes "hit")을 복제한다.
	   표는 원본이 한 번 읽고 모든 레벨의 복제본이 같이 쓴다. 파일이 없으면 이펙트 없이 동작 */
	m_pTable = make_shared<CEffectTable>();
	if (FAILED(m_pTable->Load(HIT_EFFECT_DATA, ETOUI(LEVEL::STATIC), HIT_EFFECT_OWNER)))
		m_pTable = nullptr;

	return S_OK;
}

HRESULT CHitEffect::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	return S_OK;
}

const EFFECT_DESC* CHitEffect::Pick(const string& strName)
{
	if (const EFFECT_DESC* pDesc = m_pTable->Find(strName))
		return pDesc;

	/* 이름1, 이름2 … 중 랜덤 */
	vector<const EFFECT_DESC*> Variants;
	for (uint32_t i = 1; i < 10; ++i)
	{
		const EFFECT_DESC* pDesc = m_pTable->Find(strName + to_string(i));
		if (!pDesc)
			break;
		Variants.push_back(pDesc);
	}
	if (Variants.empty())
		return nullptr;

	return Variants[CGameInstance::Get().Random_Int(0, static_cast<int32_t>(Variants.size()) - 1)];
}

void CHitEffect::Add(const BOX3& HitBox, f32_t fDir, const vector<string>& FxNames)
{
	if (!m_pTable)
		return;

	const vector<string>& Names = FxNames.empty() ? DEFAULT_FX : FxNames;
	if (1 == Names.size() && "none" == Names[0])
		return;

	/* 이펙트끼리는 같은 자리 (베기 자국 위에 불꽃), 맞을 때마다 자리는 조금씩 다르게 */
	CGameInstance& GameInstance = CGameInstance::Get();
	const float3_t vPos(
		(HitBox.vMin.x + HitBox.vMax.x) * 0.5f + GameInstance.Random(-JITTER_X, JITTER_X),
		(HitBox.vMin.y + HitBox.vMax.y) * 0.5f,
		HitBox.vMin.z + (HitBox.vMax.z - HitBox.vMin.z) * HEIGHT_RATIO + GameInstance.Random(-JITTER_Z, JITTER_Z));

	for (auto& strName : Names)
	{
		const EFFECT_DESC* pDesc = Pick(strName);
		if (!pDesc)
			continue;

		INSTANCE Instance{};
		Instance.pDesc = pDesc;
		Instance.vPosition = vPos;
		Instance.fDir = fDir;
		m_Instances.push_back(Instance);
	}
}

void CHitEffect::Update(f32_t fTimeDelta)
{
	for (auto& Instance : m_Instances)
		Instance.fTime += fTimeDelta;

	m_Instances.erase(remove_if(m_Instances.begin(), m_Instances.end(),
		[](const INSTANCE& Instance) { return Instance.fTime >= Instance.pDesc->Get_Duration(); }), m_Instances.end());
}

void CHitEffect::Late_Update(f32_t fTimeDelta)
{
	if (!m_Instances.empty())
		CGameInstance::Get().Add_RenderObject(RENDERGROUP::ACTOR, static_pointer_cast<CGameObject>(shared_from_this()));
}

HRESULT CHitEffect::Render()
{
	CEffectPlayer::DRAW_OPTION Option{};
	Option.fSortOffset = SORT_FRONT;

	for (auto& Instance : m_Instances)
	{
		Option.fScale = Instance.fScale;
		CEffectPlayer::Draw(*Instance.pDesc, Instance.vPosition, Instance.fDir, Instance.fTime, Option);
	}

	return S_OK;
}

unique_ptr<CHitEffect> CHitEffect::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CHitEffect>(new CHitEffect(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CHitEffect");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CHitEffect::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CHitEffect>(new CHitEffect(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CHitEffect");
		return nullptr;
	}

	return pInstance;
}
