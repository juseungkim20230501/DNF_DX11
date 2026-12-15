#pragma once

#include "Client_Defines.h"
#include "UIObject.h"
#include "NetSync.h"

NS_BEGIN(Client)

/* 던전 결과창 (원작 sprite_interface result.img: 배경, "Results", 큰 숫자, 등급 메달 F~SSS, 1st~4th, 항목 이름 그림)
   - 내 기록: 플레이 시간 · 받은 데미지 · 등급
   - 파티원 줄: 각자 보낸 기록(DUNGEON_RESULT)을 받는 대로 추가, 준 데미지 순으로 1st~4th
   - 몇 초 뒤 또는 Enter/Space/클릭으로 닫힘 → 레벨이 마을로 보낸다 */
class CDungeonResult final : public CUIObject
{
private:
	CDungeonResult(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CDungeonResult(const CDungeonResult& Prototype);

public:
	virtual ~CDungeonResult();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	void Open(const CNetSync::DUNGEON_RESULT& Mine, f32_t fShowTime);
	void Add_Result(const CNetSync::DUNGEON_RESULT& Result);		/* 다른 파티원 기록 (같은 사람이 또 오면 덮어씀) */
	bool_t Is_Done() const { return m_isDone; }

	/* 등급 0(F) ~ 8(SSS): 빨리 깰수록, 덜 맞을수록 높다 */
	static uint32_t Calc_Grade(f32_t fTime, uint32_t iTaken);

private:
	f32_t Draw_Number(uint32_t iValue, f32_t fX, f32_t fY) const;		/* 큰 숫자, 다음 x를 돌려줌 */
	f32_t Measure_Number(uint32_t iValue) const;

private:
	shared_ptr<CSpriteSheet>	m_pSheetCom = { nullptr };		/* ui/result */
	shared_ptr<CBitmapFont>		m_pFontCom = { nullptr };

	CNetSync::DUNGEON_RESULT		m_tMine;
	vector<CNetSync::DUNGEON_RESULT> m_Results;		/* 나 포함 */
	uint32_t						m_iGrade = {};
	f32_t							m_fTime = {};		/* 열린 뒤 지난 시간 */
	f32_t							m_fShowTime = {};
	bool_t							m_isDone = { false };

public:
	static unique_ptr<CDungeonResult> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
