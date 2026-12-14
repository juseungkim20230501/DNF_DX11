#pragma once

#include "Client_Defines.h"
#include "GameObject.h"
#include <random>

NS_BEGIN(Engine)
class CSpriteSheet;
NS_END

NS_BEGIN(Client)

/* 몬스터가 죽을 때 터지는 연출: 섬광 + 살점 파편.
   파편은 2.5D(x, y깊이, z높이)로 튀어 올라 회전하며 바닥에 몇 번 튀기고 멈춘 뒤 서서히 사라진다.
   몬스터가 지워진 뒤에도 남아야 하므로 따로 된 오브젝트다 (레벨이 몬스터를 지울 때 만든다) */
class CDeathBurst final : public CGameObject
{
public:
	typedef struct tagDeathBurstDesc : public CGameObject::GAMEOBJECT_DESC
	{
		float3_t vPosition = {};		/* 터지는 중심 (z = 몸 높이 중간쯤) */
		wstring_t strPieces;			/* 파편 시트 이름 (Resources/Sprites/common/<이름>) */
		uint32_t iCount = { 10 };
		f32_t fDir = { 1.f };			/* 맞아서 날아가던 방향 → 파편이 그쪽으로 더 많이 튄다 */
		uint32_t iSeed = {};
		uint32_t iLevel = {};			/* 파편·섬광 시트가 로드된 레벨 */
	} DEATHBURST_DESC;

private:
	typedef struct tagPiece
	{
		float3_t vPosition;
		float3_t vVelocity;
		f32_t fAngle;					/* 라디안 */
		f32_t fSpin;					/* 라디안/초 */
		uint32_t iFrame;				/* 0~3: 큰 조각 → 작은 조각 */
		bool_t isResting;
	} PIECE;

	static constexpr f32_t GRAVITY = { 1600.f };
	static constexpr f32_t BOUNCE = { 0.4f };			/* 바닥에 닿을 때 z 속도 반사 비율 */
	static constexpr f32_t REST_SPEED = { 150.f };		/* 이보다 느리게 떨어지면 튀지 않고 멈춘다 */
	static constexpr f32_t LIFE_TIME = { 1.4f };
	static constexpr f32_t FADE_TIME = { 0.5f };		/* 마지막 이만큼 동안 투명해진다 */
	static constexpr f32_t FLASH_TIME = { 0.18f };

private:
	CDeathBurst(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CDeathBurst();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual void Late_Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

private:
	shared_ptr<CSpriteSheet> m_pPieceCom = { nullptr };
	shared_ptr<CSpriteSheet> m_pFlashCom = { nullptr };
	vector<PIECE> m_Pieces;
	float3_t m_vCenter = {};
	f32_t m_fTime = {};

public:
	static unique_ptr<CDeathBurst> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
