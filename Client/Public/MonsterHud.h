#pragma once

#include "Client_Defines.h"
#include "UIObject.h"

NS_BEGIN(Client)

/* 몬스터 HP 막대 (화면 위 가운데, 원작 monster_hp_ver2 그림)
   - 내가 마지막으로 때린 몬스터를 보여 준다. 죽거나 한동안 안 때리면 사라짐
   - HP를 여러 줄로 나눠(몬스터 데이터 hp_lines) 줄마다 색을 바꿔 깎는다. 뒤에는 다음 줄 색, 오른쪽에 남은 줄 수 "x N"
   - 깎인 부분은 흰색으로 잠깐 남았다가 줄어든다 (얼마나 깎였는지 보이게)
   - 보스(데이터 boss)는 두꺼운 막대 */
class CMonsterHud final : public CUIObject
{
private:
	CMonsterHud(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CMonsterHud(const CMonsterHud& Prototype);

public:
	virtual ~CMonsterHud();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* 내가 몬스터를 때릴 때마다 레벨이 부른다 */
	void Set_Target(const shared_ptr<class CMonster>& pMonster);

private:
	shared_ptr<CSpriteSheet>	m_pSheetCom = { nullptr };		/* ui/monster_hp */
	shared_ptr<CBitmapFont>		m_pFontCom = { nullptr };

	weak_ptr<class CMonster>	m_pTarget;
	f32_t						m_fTrailHP = {};		/* 흰 막대 끝 (깎이기 전 HP에서 천천히 내려옴) */
	f32_t						m_fTrailDelay = {};		/* 맞은 뒤 흰 막대가 줄기 시작할 때까지 */
	f32_t						m_fIdleTime = {};		/* 마지막으로 때린 뒤 지난 시간 */
	f32_t						m_fDeadTime = {};		/* HP 0이 된 뒤 지난 시간 */

public:
	static unique_ptr<CMonsterHud> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
