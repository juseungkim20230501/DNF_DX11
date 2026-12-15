#include "EffectPlayer.h"

#include "GameInstance.h"

namespace
{
	/* 이펙트가 보이기 시작하는 순간의 소리 (위치 = 화면 좌우 팬) */
	void Play_EffectSound(const EFFECT_DESC* pDesc, const float3_t& vPosition)
	{
		if (pDesc && !pDesc->strSound.empty())
			CGameInstance::Get().Play_Sound_At(pDesc->strSound, vPosition.x);
	}
}

void CEffectPlayer::Spawn(const EFFECT_DESC* pDesc, const float3_t& vPosition, f32_t fDir)
{
	if (!pDesc)
		return;

	Play_EffectSound(pDesc, vPosition);

	/* 그림이 있으면 자기 자신도 재생 (조합 전용 이펙트는 그림 없이 하위 이펙트만) */
	if (pDesc->pSheet)
	{
		INSTANCE Instance{};
		Instance.pDesc = pDesc;
		Instance.vPosition = vPosition;
		Instance.fDir = fDir;
		m_Instances.push_back(Instance);
	}

	Spawn_Parts(pDesc, vPosition, fDir);
}

void CEffectPlayer::Spawn_Projectile(const EFFECT_DESC* pDesc, const string& strName, const ACTION_DESC* pProjectile, const float3_t& vPosition, f32_t fDir)
{
	if (!pDesc || !pProjectile)
		return;

	/* 그림이 없어도 판정을 들고 있어야 하므로 항상 넣는다 (그리기는 Draw가 시트 없으면 건너뜀) */
	INSTANCE Instance{};
	Instance.pDesc = pDesc;
	Instance.vPosition = vPosition;
	Instance.fDir = fDir;
	Instance.strProjectile = strName;
	Instance.pProjectile = pProjectile;
	Instance.fSpeed = pProjectile->tProjectile.fSpeed;
	Instance.fLife = pProjectile->tProjectile.fLife;
	m_Instances.push_back(Instance);
	Play_EffectSound(pDesc, vPosition);

	Spawn_Parts(pDesc, vPosition, fDir);
}

void CEffectPlayer::Spawn_Parts(const EFFECT_DESC* pDesc, const float3_t& vPosition, f32_t fDir)
{
	for (auto& Part : pDesc->Parts)
	{
		if (!Part.pDesc || !Part.pDesc->pSheet)
			continue;

		INSTANCE Instance{};
		Instance.pDesc = Part.pDesc;
		Instance.pPart = &Part;
		Instance.fBaseDir = fDir;
		Instance.fDir = Part.isFlip ? -fDir : fDir;
		Instance.vAnchor = float3_t(vPosition.x + Part.vOffset.x * fDir, vPosition.y + Part.vOffset.y, vPosition.z + Part.vOffset.z);
		Instance.fTime = -Part.fDelay;
		Update_Orbit(Instance);
		if (Instance.fTime >= 0.f)
			Play_EffectSound(Part.pDesc, Instance.vPosition);
		m_Instances.push_back(Instance);
	}
}

void CEffectPlayer::Update_Orbit(INSTANCE& Instance)
{
	const EFFECT_PART* pPart = Instance.pPart;
	if (!pPart)
		return;

	Instance.vPosition = Instance.vAnchor;
	if (0.f == pPart->vOrbit.x && 0.f == pPart->vOrbit.y)
		return;

	/* 각도는 부모가 생긴 시각부터 (같은 공전 값이면 지연이 달라도 같은 자리). orbit_end 뒤로는 멈춘다 */
	f32_t fTime = Instance.fTime + pPart->fDelay;
	if (pPart->fOrbitEnd >= 0.f)
		fTime = min(fTime, pPart->fOrbitEnd);

	const f32_t fAngle = XMConvertToRadians(pPart->vOrbit.w + pPart->vOrbit.z * fTime);
	Instance.vPosition.x += pPart->vOrbit.x * cosf(fAngle) * Instance.fBaseDir;
	Instance.vPosition.y += pPart->vOrbit.y * sinf(fAngle);
}

f32_t CEffectPlayer::Get_Life(const INSTANCE& Instance)
{
	if (Instance.Is_Projectile())
		return Instance.fLife;
	if (Instance.pPart && Instance.pPart->fLife > 0.f)
		return Instance.pPart->fLife;
	return Instance.pDesc->Get_Duration();
}

void CEffectPlayer::Update(f32_t fTimeDelta)
{
	for (auto& Instance : m_Instances)
	{
		/* 하위 이펙트는 delay만큼 음수 시간에서 시작 → 0을 넘는 순간(보이기 시작) 소리 */
		const bool_t isWaiting = Instance.fTime < 0.f;
		Instance.fTime += fTimeDelta;
		if (isWaiting && Instance.fTime >= 0.f)
			Play_EffectSound(Instance.pDesc, Instance.vPosition);

		/* 투사체: 바라보는 방향으로 날아간다 (높이·깊이는 그대로) */
		if (Instance.Is_Projectile())
			Instance.vPosition.x += Instance.fSpeed * Instance.fDir * fTimeDelta;
		else
			Update_Orbit(Instance);
	}

	/* 수명이 끝난 투사체는 따로 모아 둔다 (end 투사체) → 그리고 지운다 */
	m_EndedProjectiles.clear();
	for (auto& Instance : m_Instances)
		if (Instance.Is_Projectile() && Instance.fTime >= Get_Life(Instance) && !Instance.pProjectile->tProjectile.strEnd.empty())
			m_EndedProjectiles.push_back(Instance);

	m_Instances.erase(remove_if(m_Instances.begin(), m_Instances.end(),
		[](const INSTANCE& Instance) { return Instance.fTime >= Get_Life(Instance); }), m_Instances.end());
}

void CEffectPlayer::Render() const
{
	for (auto& Instance : m_Instances)
	{
		if (Instance.fTime < 0.f)
			continue;

		const f32_t fLife = Get_Life(Instance);
		DRAW_OPTION Option{};

		if (Instance.Is_Projectile())
		{
			Option.ePlay = PLAY::LOOP;
			if (Instance.fTime > fLife - PROJECTILE_FADE_TIME)
				Option.fAlpha = max(0.f, (fLife - Instance.fTime) / PROJECTILE_FADE_TIME);
		}
		else if (const EFFECT_PART* pPart = Instance.pPart)
		{
			Option.ePlay = pPart->isLoop ? PLAY::LOOP : PLAY::HOLD;
			Option.fSortOffset = pPart->fSortOffset;
			Option.fScale = pPart->fScale;
			if (pPart->fFadeIn > 0.f && Instance.fTime < pPart->fFadeIn)
				Option.fAlpha = Instance.fTime / pPart->fFadeIn;
			if (pPart->fFadeOut > 0.f && Instance.fTime > fLife - pPart->fFadeOut)
				Option.fAlpha = min(Option.fAlpha, max(0.f, (fLife - Instance.fTime) / pPart->fFadeOut));
		}

		Draw(*Instance.pDesc, Instance.vPosition, Instance.fDir, Instance.fTime, Option);
	}
}

void CEffectPlayer::Draw(const EFFECT_DESC& Desc, const float3_t& vPosition, f32_t fDir, f32_t fTime, const DRAW_OPTION& Option)
{
	if (!Desc.pSheet || fTime < 0.f || Option.fAlpha <= 0.f)
		return;

	const uint32_t iStep = static_cast<uint32_t>(fTime * Desc.fFps);

	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.vFootPos = float2_t(roundf(vPosition.x), roundf(vPosition.y - vPosition.z));
	DrawDesc.vPivot = Desc.vPivot;
	DrawDesc.fDir = fDir;
	DrawDesc.vTransform = float4_t(Desc.vScale.x * Option.fScale, 0.f, 0.f, Desc.vScale.y * Option.fScale);
	DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, Option.fAlpha);
	DrawDesc.eGroup = Desc.isGround ? RENDERGROUP::SHADOW : RENDERGROUP::ACTOR;
	DrawDesc.fSortY = vPosition.y + Option.fSortOffset;	/* 캐릭터와 같은 깊이로 정렬. 같은 y면 캐릭터 다음에 넣으므로 앞에 그려진다 */

	/* 레이어 순서대로: 그림자(일반 알파) → 빛(가산) */
	for (auto& Layer : Desc.Layers)
	{
		const uint32_t iCount = Layer.iFrameTo - Layer.iFrameFrom + 1;
		uint32_t iLocal = iStep;
		switch (Option.ePlay)
		{
		case PLAY::ONCE:	if (iStep >= iCount) continue;	break;
		case PLAY::LOOP:	iLocal = iStep % iCount;		break;
		case PLAY::HOLD:	iLocal = min(iStep, iCount - 1);	break;
		}

		DrawDesc.iFrame = Layer.iFrameFrom + iLocal + Option.iFrameOffset;
		DrawDesc.ePass = Layer.ePass;
		Desc.pSheet->Draw(DrawDesc);
	}
}
