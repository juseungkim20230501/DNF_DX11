#pragma once

#include "UIObject.h"

NS_BEGIN(Engine)

/* 화면 전체 암전 (장면 전환용).
   - Fade_Out: 지금 어둡기에서 검정까지, Fade_In: 지금 어둡기에서 투명까지. 시간은 호출하는 쪽이 정한다
   - 호출하는 쪽은 Is_Black()이 되면 장면을 바꾸고 Fade_In을 부른다 (콜백 없음 → 누가 바꾸는지 코드에서 바로 보임)
   - 진행 중에 반대 방향을 부르면 그 자리에서 방향만 바뀐다 (튀지 않음)
   UI 레이어에 가장 나중에 넣어 다른 UI보다 위에 그린다 */
class ENGINE_DLL CScreenFade final : public CUIObject
{
private:
	CScreenFade(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CScreenFade(const CScreenFade& Prototype);

public:
	virtual ~CScreenFade();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	void Fade_Out(f32_t fTime) { Start(1.f, fTime); }
	void Fade_In(f32_t fTime) { Start(0.f, fTime); }
	/* 바로 그 어둡기로 (예: 레벨 첫 프레임을 검정으로 시작) */
	void Set_Darkness(f32_t fDarkness) { m_fDarkness = m_fTarget = clamp(fDarkness, 0.f, 1.f); m_fSpeed = 0.f; }

	f32_t Get_Darkness() const { return m_fDarkness; }
	bool_t Is_Black() const { return m_fTarget >= 1.f && m_fDarkness >= 1.f; }
	bool_t Is_Clear() const { return m_fTarget <= 0.f && m_fDarkness <= 0.f; }

private:
	f32_t m_fDarkness = {};
	f32_t m_fTarget = {};
	f32_t m_fSpeed = {};		/* 초당 어둡기 변화량 */

private:
	void Start(f32_t fTarget, f32_t fTime);

public:
	static unique_ptr<CScreenFade> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
