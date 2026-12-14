#include "Animator.h"

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

f32_t CAnimator::tagAnimClip::Get_FrameTime(uint32_t iLocal) const
{
	if (fFps <= 0.f)
		return 0.f;

	auto iter = Holds.find(iLocal);
	return 1.f / fFps + (iter != Holds.end() ? iter->second : 0.f);
}

f32_t CAnimator::tagAnimClip::Get_FrameStartTime(uint32_t iLocal) const
{
	if (fFps <= 0.f)
		return 0.f;

	f32_t fTime = iLocal / fFps;
	for (auto& [iFrame, fHold] : Holds)
	{
		if (iFrame < iLocal)
			fTime += fHold;
	}
	return fTime;
}

CAnimator::CAnimator(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CComponent { pDevice, pContext }
{
}

CAnimator::~CAnimator()
{
}

HRESULT CAnimator::Initialize_Prototype(const tchar_t* pAnimFilePath)
{
	m_strFilePath = pAnimFilePath;

	ifstream File(pAnimFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return E_FAIL;

	m_vPivot = float2_t(Json["pivot"]["x"].get<f32_t>(), Json["pivot"]["y"].get<f32_t>());

	for (auto& [strName, Clip] : Json["anims"].items())
	{
		ANIM_CLIP Desc{};
		Desc.iStart = Clip["start"].get<uint32_t>();
		Desc.iEnd = Clip["end"].get<uint32_t>();
		Desc.fFps = Clip["fps"].get<f32_t>();
		Desc.isLoop = Clip["loop"].get<bool_t>();
		Desc.isReverse = Clip.value("reverse", false);
		if (Clip.contains("hold") && Clip["hold"].is_object())
		{
			for (auto& [strFrame, fHold] : Clip["hold"].items())
				Desc.Holds[static_cast<uint32_t>(stoul(strFrame))] = fHold.get<f32_t>();
		}

		m_Clips.emplace(strName, Desc);
	}

	return S_OK;
}

HRESULT CAnimator::Initialize(void* pArg)
{
	/* 복제본마다 재생 상태는 따로 가진다. m_pClip은 원본 맵을 가리키므로 다시 찾는다. */
	m_pClip = nullptr;
	m_strClipName.clear();

	return S_OK;
}

void CAnimator::Play(const string& strClipName, bool_t isRestart)
{
	if (!isRestart && m_strClipName == strClipName)
		return;

	ANIM_CLIP* pClip = Find_Clip(strClipName);
	if (!pClip)
		return;

	m_strClipName = strClipName;
	m_pClip = pClip;
	m_iFrame = pClip->iStart;
	m_fTimeAcc = 0.f;
	m_isFinished = false;
}

void CAnimator::Seek(f32_t fTime)
{
	if (!m_pClip || m_pClip->fFps <= 0.f)
		return;

	const uint32_t iLength = Get_ClipLength();
	const f32_t fTotal = m_pClip->Get_FrameStartTime(iLength);	/* 클립 전체 길이 (hold 포함) */

	fTime = max(0.f, fTime);
	m_isFinished = false;
	if (fTime >= fTotal)
	{
		if (m_pClip->isLoop && fTotal > 0.f)
			fTime = fmodf(fTime, fTotal);
		else
		{
			m_iFrame = m_pClip->iEnd;
			m_fTimeAcc = 0.f;
			m_isFinished = true;
			return;
		}
	}

	/* fTime이 들어가는 프레임 찾기 */
	uint32_t iLocal = 0;
	while (iLocal + 1 < iLength && m_pClip->Get_FrameStartTime(iLocal + 1) <= fTime)
		++iLocal;

	m_iFrame = m_pClip->iStart + iLocal;
	m_fTimeAcc = fTime - m_pClip->Get_FrameStartTime(iLocal);
}

void CAnimator::Update(f32_t fTimeDelta)
{
	if (!m_pClip || m_isFinished || m_isPaused || m_pClip->fFps <= 0.f)
		return;

	m_fTimeAcc += fTimeDelta;

	/* 프레임마다 머무는 시간이 다를 수 있다 (hold) */
	while (m_fTimeAcc >= m_pClip->Get_FrameTime(Get_LocalFrame()))
	{
		m_fTimeAcc -= m_pClip->Get_FrameTime(Get_LocalFrame());

		if (m_iFrame < m_pClip->iEnd)
			++m_iFrame;
		else if (m_pClip->isLoop)
			m_iFrame = m_pClip->iStart;
		else
		{
			m_isFinished = true;
			m_fTimeAcc = 0.f;
			break;
		}
	}
}

void CAnimator::Step(int32_t iDelta)
{
	if (!m_pClip)
		return;

	/* 구간 안에서 순환 (디버깅용 한 프레임씩 넘기기) */
	const int32_t iCount = static_cast<int32_t>(m_pClip->iEnd) - static_cast<int32_t>(m_pClip->iStart) + 1;
	if (iCount <= 0)
		return;

	int32_t iLocal = static_cast<int32_t>(m_iFrame) - static_cast<int32_t>(m_pClip->iStart) + iDelta;
	iLocal = ((iLocal % iCount) + iCount) % iCount;

	m_iFrame = m_pClip->iStart + static_cast<uint32_t>(iLocal);
	m_fTimeAcc = 0.f;
	m_isFinished = false;
}

HRESULT CAnimator::Save() const
{
	nlohmann::json Json;
	Json["pivot"] = { { "x", m_vPivot.x }, { "y", m_vPivot.y } };

	for (auto& [strName, Clip] : m_Clips)
	{
		Json["anims"][strName] = { { "start", Clip.iStart }, { "end", Clip.iEnd }, { "fps", Clip.fFps }, { "loop", Clip.isLoop } };
		if (Clip.isReverse)
			Json["anims"][strName]["reverse"] = true;
		for (auto& [iFrame, fHold] : Clip.Holds)
			Json["anims"][strName]["hold"][to_string(iFrame)] = fHold;
	}

	ofstream File(m_strFilePath);
	if (!File.is_open())
		return E_FAIL;

	File << Json.dump(1);

	return S_OK;
}

CAnimator::ANIM_CLIP* CAnimator::Find_Clip(const string& strClipName)
{
	auto iter = m_Clips.find(strClipName);

	if (iter == m_Clips.end())
		return nullptr;

	return &iter->second;
}

unique_ptr<CAnimator> CAnimator::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAnimFilePath)
{
	auto pInstance = unique_ptr<CAnimator>(new CAnimator(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype(pAnimFilePath)))
	{
		MSG_BOX("Failed to Created: CAnimator");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CAnimator::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CAnimator>(new CAnimator(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned: CAnimator");
		return nullptr;
	}

	return pInstance;
}
