#pragma once

#include "Component.h"

NS_BEGIN(Engine)

/* anim.json의 모션 구간(start~end 프레임, fps, loop)을 재생해서 현재 시트 프레임 번호를 알려준다. */
class ENGINE_DLL CAnimator final : public CComponent
{
public:
	typedef struct tagAnimClip
	{
		uint32_t iStart = {};
		uint32_t iEnd = {};
		f32_t fFps = { 10.f };
		bool_t isLoop = { true };
		bool_t isReverse = { false };	/* end → start 순서로 재생 (클립 안 프레임 번호·hold는 재생 순서 기준) */
		map<uint32_t, f32_t> Holds;		/* 클립 안 프레임 → 추가로 머무는 시간(초). 예: 공격 전 들어 올린 자세에서 잠깐 멈춤 */

		f32_t Get_FrameTime(uint32_t iLocal) const;		/* 그 프레임이 화면에 머무는 시간 = 1/fps + hold */
		f32_t Get_FrameStartTime(uint32_t iLocal) const;	/* 클립 시작부터 그 프레임이 시작되는 시각 */
	} ANIM_CLIP;

private:
	CAnimator(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CAnimator();

public:
	virtual HRESULT Initialize_Prototype(const tchar_t* pAnimFilePath);
	virtual HRESULT Initialize(void* pArg) override;

public:
	void Play(const string& strClipName, bool_t isRestart = false);
	void Update(f32_t fTimeDelta);
	/* 클립 시작부터 fTime초 지점으로 바로 옮긴다 (반복 클립은 길이로 나눈 나머지, 아니면 끝 프레임에서 멈춤).
	   네트워크 원격 캐릭터처럼 "받은 클립 시간"을 그대로 보여 줄 때 쓴다 */
	void Seek(f32_t fTime);
	void Step(int32_t iDelta);
	HRESULT Save() const;

public:
	/* 그릴 시트 프레임. 내부 m_iFrame은 항상 정방향으로 세고, 역재생 클립이면 여기서 뒤집는다 (시간·캔슬·hit 계산은 재생 순서 그대로) */
	uint32_t Get_Frame() const { return (m_pClip && m_pClip->isReverse) ? m_pClip->iStart + m_pClip->iEnd - m_iFrame : m_iFrame; }
	bool_t Is_Finished() const { return m_isFinished; }
	bool_t Is_Paused() const { return m_isPaused; }
	void Set_Paused(bool_t isPaused) { m_isPaused = isPaused; }
	const string& Get_ClipName() const { return m_strClipName; }

	/* 지금 클립 안에서 몇 번째 프레임인지(0부터)와 클립 길이. 캔슬·히트 시점을 프레임 번호로 정할 때 쓴다 */
	uint32_t Get_LocalFrame() const { return m_pClip ? m_iFrame - m_pClip->iStart : 0; }
	uint32_t Get_ClipLength() const { return m_pClip ? m_pClip->iEnd - m_pClip->iStart + 1 : 0; }
	/* 클립 시작부터 흐른 시간(초). 이펙트처럼 클립과 다른 속도로 도는 것을 프레임에 맞춰 보여 줄 때 쓴다 */
	f32_t Get_ClipTime() const { return (m_pClip && m_pClip->fFps > 0.f) ? m_pClip->Get_FrameStartTime(Get_LocalFrame()) + m_fTimeAcc : 0.f; }
	/* 지금 클립의 프레임 시작 시각 (hold 반영) */
	f32_t Get_FrameStartTime(uint32_t iLocal) const { return m_pClip ? m_pClip->Get_FrameStartTime(iLocal) : 0.f; }
	f32_t Get_ClipFps() const { return m_pClip ? m_pClip->fFps : 0.f; }
	const map<string, ANIM_CLIP>& Get_Clips() const { return m_Clips; }
	ANIM_CLIP* Find_Clip(const string& strClipName);

	/* 원본 캔버스에서 캐릭터 발밑 위치 (대기 프레임으로 실측) */
	float2_t Get_Pivot() const { return m_vPivot; }
	void Set_Pivot(const float2_t& vPivot) { m_vPivot = vPivot; }

private:
	wstring_t m_strFilePath;
	map<string, ANIM_CLIP> m_Clips;
	float2_t m_vPivot = {};

private:
	string m_strClipName;
	ANIM_CLIP* m_pClip = { nullptr };
	uint32_t m_iFrame = {};
	f32_t m_fTimeAcc = {};
	bool_t m_isFinished = { false };
	bool_t m_isPaused = { false };

public:
	static unique_ptr<CAnimator> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAnimFilePath);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
