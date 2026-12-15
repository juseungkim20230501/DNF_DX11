#pragma once

#include "Client_Defines.h"
#include "GameObject.h"
#include <random>

NS_BEGIN(Engine)
class CSpriteSheet;
NS_END

NS_BEGIN(Client)

/* 데미지 숫자. 레벨마다 하나 만들어 두고 맞을 때마다 Add로 숫자를 넣는다 (숫자 하나마다 오브젝트를 만들지 않는다).
   그림은 원작 데미지 폰트(숫자 0~9를 색깔별로 10장씩 모은 시트)를 자릿수대로 이어 붙인다.
   - 맞은 순간 크게 튀어나왔다가(pop) 원래 크기로 줄고, 위로 떠오르며 사라진다
   - 같은 대상이 짧은 시간에 연속으로 맞으면 숫자가 겹치지 않게 한 칸씩 위로 쌓는다
   설정은 Resources/Data/damage_font.json (색 = styles의 '0' 프레임 번호) */
class CDamageFont final : public CGameObject
{
public:
	enum class STYLE : uint8_t { MONSTER, PLAYER, END };	/* 누가 맞았나 → 색 */

	typedef struct tagDamageFontDesc : public CGameObject::GAMEOBJECT_DESC
	{
		uint32_t iLevel = {};			/* 숫자 시트가 로드된 레벨 */
	} DAMAGEFONT_DESC;

private:
	typedef struct tagDamageText
	{
		float3_t vPosition;				/* 처음 뜬 자리 (머리 위, 월드) */
		int32_t iValue;
		STYLE eStyle;
		f32_t fTime;
		const void* pTarget;			/* 같은 대상인지 비교용 (역참조하지 않는다) */
		f32_t fBaseHeight;				/* 처음부터 올라가 있는 높이 (랜덤) */
	} DAMAGE_TEXT;

	typedef struct tagSettings
	{
		uint32_t iStyleFrame[ETOUI(STYLE::END)] = { 0, 40 };
		f32_t fSpacing = { -3.f };		/* 자릿수 사이 간격 (기울어진 글자라 조금 겹친다) */
		f32_t fLife = { 0.9f };
		f32_t fFade = { 0.3f };			/* 마지막 이만큼 동안 투명해진다 */
		f32_t fRise = { 45.f };			/* 사는 동안 떠오르는 높이 */
		f32_t fPopScale = { 1.8f };		/* 처음 크기 배율 */
		f32_t fPopTime = { 0.08f };		/* 처음 크기 → 1배까지 걸리는 시간 */
		f32_t fJitterX = { 25.f };		/* 뜨는 자리를 좌우로 ± 이만큼 랜덤 (한 자리에만 겹쳐 뜨지 않게) */
		f32_t fJitterZ = { 20.f };		/* 위로 0 ~ 이만큼 랜덤 */
	} SETTINGS;

private:
	CDamageFont(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CDamageFont();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual void Late_Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* vHeadPos: 숫자 가운데 아래가 올 자리 (x, y깊이, z높이). pTarget: 같은 대상인지 비교용 */
	void Add(const float3_t& vHeadPos, int32_t iValue, STYLE eStyle, const void* pTarget);

private:
	shared_ptr<CSpriteSheet> m_pFontCom = { nullptr };
	SETTINGS m_tSettings;
	mt19937 m_Random{ random_device{}() };
	vector<DAMAGE_TEXT> m_Texts;

private:
	HRESULT Load_Settings(const tchar_t* pFilePath);
	f32_t Measure(const string& strDigits, uint32_t iFirstFrame) const;
	f32_t Get_Height(const DAMAGE_TEXT& Text) const;

public:
	static unique_ptr<CDamageFont> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
