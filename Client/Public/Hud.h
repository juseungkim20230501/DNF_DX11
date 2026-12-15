#pragma once

#include "Client_Defines.h"
#include "UIObject.h"

NS_BEGIN(Client)

/* 내 HUD (원작 2026 HUD 그림: hud_2026/hud 2번 = HP 구슬 · 가운데 판 · MP 구슬)
   - 왼쪽 구슬: HP. 원작 hpmp_vessel(회색 액체 텍스처 32프레임)을 빨갛게 곱해 아래에서부터 HP 비율만큼 채운다
   - 가운데: 퀵슬롯 6칸 (스킬 아이콘 + 키 이름 + 쿨타임 어둡게 덮기·남은 초 + 끝나면 반짝)
   - 오른쪽 구슬: MP (이 모작에는 MP가 없어서 항상 가득, 장식)
   레벨이 매 프레임 로컬 플레이어를 알려 준다 (Set_Player) */
class CHud final : public CUIObject
{
private:
	CHud(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CHud(const CHud& Prototype);

public:
	virtual ~CHud();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	void Set_Player(const shared_ptr<class CPlayer>& pPlayer) { m_pPlayer = pPlayer; }

private:
	void Render_Orb(f32_t fX, f32_t fY, f32_t fRatio, const float4_t& vColor) const;
	float2_t Get_Origin() const;		/* HUD 그림 왼쪽 위 (화면 아래 가운데) */

private:
	shared_ptr<CSpriteSheet>	m_pHudCom = { nullptr };		/* ui/hud */
	shared_ptr<CSpriteSheet>	m_pVesselCom = { nullptr };		/* ui/hpmp_vessel */
	shared_ptr<CSpriteSheet>	m_pIconCom = { nullptr };		/* ui/skillicon_swordman */
	shared_ptr<CBitmapFont>		m_pFontCom = { nullptr };

	weak_ptr<class CPlayer>		m_pPlayer;
	f32_t						m_fTime = {};
	f32_t						m_fShownHP = { -1.f };				/* 구슬은 바뀐 HP 쪽으로 부드럽게 따라간다 (-1 = 처음) */
	f32_t						m_fPrevCooldown[6] = {};			/* 지난 프레임 남은 쿨타임 (끝나는 순간 반짝) */
	f32_t						m_fReadyFlash[6] = {};

public:
	static unique_ptr<CHud> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
