#include "Actor.h"

#include "GameInstance.h"

CActor::CActor(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CActor::~CActor()
{
}

HRESULT CActor::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (pArg)
	{
		auto pDesc = static_cast<ACTOR_DESC*>(pArg);
		Set_Position(pDesc->vPosition);
		m_fDir = pDesc->fDir;
	}

	return S_OK;
}

void CActor::Late_Update(f32_t fTimeDelta)
{
	/* 슈퍼아머 외곽선 색 주기용 시간 (히트스톱과 상관없이 계속 흐른다) */
	m_fOutlineTime += fTimeDelta;

	/* 떨림은 히트스톱과 따로 줄어든다 (쿨타임 거절 떨림은 시뮬레이션을 멈추지 않는다) */
	m_fJitterTime = max(0.f, m_fJitterTime - fTimeDelta);
	m_fVoiceTime = max(0.f, m_fVoiceTime - fTimeDelta);
	m_fFreezeElapsed += fTimeDelta;
	m_fBlackoutTime = max(0.f, m_fBlackoutTime - fTimeDelta);

	if (m_tCancelGhost.fTime >= 0.f && (m_tCancelGhost.fTime += fTimeDelta) >= CANCEL_GHOST_TIME)
		m_tCancelGhost.fTime = -1.f;

	/* 버프 시간 */
	m_fBuffTime += fTimeDelta;
	for (auto& Buff : m_Buffs)
	{
		Buff.fTime -= fTimeDelta;
		/* 일정 간격마다 문양이 하나씩 차례로 생긴다 */
		if (Buff.fGrow > 0.f && Buff.iStacks < Buff.iMax && (Buff.fGrowTimer += fTimeDelta) >= Buff.fGrow)
		{
			Buff.fGrowTimer -= Buff.fGrow;
			++Buff.iStacks;
		}
	}
	m_Buffs.erase(remove_if(m_Buffs.begin(), m_Buffs.end(), [](const BUFF& Buff) { return Buff.fTime <= 0.f; }), m_Buffs.end());

	/* 슈퍼아머가 생긴 순간 (지난 프레임엔 없었음) → 크게 그렸다가 줄어드는 외곽선 시작 */
	const bool_t isSuperArmor = Is_SuperArmor() && Is_Alive();
	if (isSuperArmor && !m_wasSuperArmor)
	{
		m_fSuperArmorGainTime = 0.f;
		m_fOutlineTime = 0.f;		/* 색 주기도 처음(노랑)부터 */
	}
	else
		m_fSuperArmorGainTime = min(SUPERARMOR_GAIN_TIME, m_fSuperArmorGainTime + fTimeDelta);
	m_wasSuperArmor = isSuperArmor;

	CGameInstance::Get().Add_RenderObject(RENDERGROUP::ACTOR, static_pointer_cast<CGameObject>(shared_from_this()));
}

HRESULT CActor::Render()
{
	const float3_t vPosition = Get_Position();
	const float2_t vGroundPos = float2_t(roundf(vPosition.x), roundf(vPosition.y));

	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.iFrame = m_pAnimatorCom->Get_Frame();
	DrawDesc.vPivot = m_pAnimatorCom->Get_Pivot();
	DrawDesc.fDir = m_fDir;

	/* 그림자: 점프해도 바닥(z = 0)에 남는다. 몸 프레임을 세로로 눌러 기울인 검은 반투명 실루엣 */
	if (m_iShadowLayer < m_SpriteComs.size())
	{
		DrawDesc.vFootPos = vGroundPos;
		DrawDesc.vTransform = float4_t(1.f, -0.5f, 0.f, 0.3f);
		DrawDesc.vColor = float4_t(0.f, 0.f, 0.f, 0.45f * m_fAlpha);
		DrawDesc.eGroup = RENDERGROUP::SHADOW;
		m_SpriteComs[m_iShadowLayer]->Draw(DrawDesc);
	}

	/* 레이어: 정렬 키는 바닥 깊이 y (점프 중에도 y 기준이라 앞뒤 관계가 유지된다) */
	DrawDesc.vFootPos = Get_FootScreenPos();
	DrawDesc.vTransform = float4_t(1.f, 0.f, 0.f, 1.f);
	DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, m_fAlpha);
	DrawDesc.eGroup = RENDERGROUP::ACTOR;
	DrawDesc.fSortY = vPosition.y;

	/* 슈퍼아머 외곽선: 모든 파츠(몸·무기)의 외곽선을 먼저 넣고, 그 위에 파츠를 전부 그린다.
	   같은 정렬 y + stable_sort라 넣은 순서대로 그려진다 → 파츠끼리 겹친 안쪽 선은 다른 파츠에 덮이고
	   합쳐진 실루엣의 바깥 테두리만 남는다 (몸만 둘러지고 무기는 빠지는 일이 없다) */
	if (Is_SuperArmor() && Is_Alive())
	{
		CSpriteSheet::DRAW_DESC OutlineDesc = DrawDesc;
		OutlineDesc.ePass = SPRITE_PASS::OUTLINE;
		OutlineDesc.fExpand = static_cast<f32_t>(OUTLINE_WIDTH);
		OutlineDesc.vColor = Get_SuperArmorColor();
		OutlineDesc.vColor.w *= m_fAlpha;

		/* 생긴 순간: 몸 중심 기준으로 크게(1.3배) 그린 실루엣(외곽선 색으로 채움)이 1배까지 줄어들며 몸 뒤로 들어간다.
		   파츠마다 채워 그리므로 겹쳐도 합친 실루엣 하나로 보인다 */
		if (m_fSuperArmorGainTime < SUPERARMOR_GAIN_TIME)
		{
			const f32_t fRemain = 1.f - m_fSuperArmorGainTime / SUPERARMOR_GAIN_TIME;
			const f32_t fScale = 1.f + (SUPERARMOR_GAIN_SCALE - 1.f) * fRemain * fRemain;	/* 처음 빨리, 끝에서 천천히 */

			/* 발밑 기준 변환이므로 발밑을 옮겨 몸 중심 기준 확대로 만든다: F' = C + s(F − C) */
			const float2_t vFoot = DrawDesc.vFootPos;
			const float2_t vCenter = float2_t(vFoot.x + m_tHurtBox.fOffsetX * m_fDir, vFoot.y - m_tHurtBox.fHeight * 0.5f);

			CSpriteSheet::DRAW_DESC GainDesc = OutlineDesc;
			GainDesc.vFootPos = float2_t(vCenter.x + fScale * (vFoot.x - vCenter.x), vCenter.y + fScale * (vFoot.y - vCenter.y));
			GainDesc.vTransform = float4_t(fScale, 0.f, 0.f, fScale);

			GainDesc.ePass = SPRITE_PASS::SILHOUETTE;
			GainDesc.fExpand = 0.f;
			for (auto& pSpriteCom : m_SpriteComs)
				pSpriteCom->Draw(GainDesc);
		}

		for (auto& pSpriteCom : m_SpriteComs)
			pSpriteCom->Draw(OutlineDesc);
	}

	/* 캔슬 잔상: 끊긴 순간의 자세를 그 자리에 흰 실루엣으로. 처음 진하게 → 빠르게 옅어진다 (캐릭터보다 먼저 넣어 같은 깊이면 몸 뒤) */
	if (m_tCancelGhost.fTime >= 0.f)
	{
		const f32_t fRemain = 1.f - m_tCancelGhost.fTime / CANCEL_GHOST_TIME;
		CSpriteSheet::DRAW_DESC GhostDesc = DrawDesc;
		GhostDesc.iFrame = m_tCancelGhost.iFrame;
		GhostDesc.vPivot = m_tCancelGhost.vPivot;
		GhostDesc.vFootPos = m_tCancelGhost.vFootPos;
		GhostDesc.fDir = m_tCancelGhost.fDir;
		GhostDesc.fSortY = m_tCancelGhost.fSortY;
		GhostDesc.ePass = SPRITE_PASS::SILHOUETTE;
		GhostDesc.vColor = float4_t(1.f, 1.f, 1.f, CANCEL_GHOST_ALPHA * fRemain * fRemain * m_fAlpha);
		for (auto& pSpriteCom : m_SpriteComs)
			pSpriteCom->Draw(GhostDesc);
	}

	/* 빙결: 얼음 덩어리 뒤판을 몸 뒤에 */
	if (Is_Frozen())
		Draw_FreezeLayer(m_pFreezeBack, -0.5f, 1.f);

	/* 검은 실루엣 (불·얼음 타격) / 빙결 중에는 푸른색 */
	if (m_fBlackoutTime > 0.f)
	{
		DrawDesc.ePass = SPRITE_PASS::SILHOUETTE;
		DrawDesc.vColor = float4_t(0.f, 0.f, 0.f, m_fAlpha);
	}
	else if (Is_Frozen())
		DrawDesc.vColor = float4_t(0.6f, 0.8f, 1.f, m_fAlpha);

	for (auto& pSpriteCom : m_SpriteComs)
		pSpriteCom->Draw(DrawDesc);

	/* 앞판은 검은 실루엣이 끝날 무렵부터 서서히 (처음엔 얼음 안 실루엣이 보이고, 점점 얼음에 덮인다) */
	if (Is_Frozen())
	{
		const f32_t fFront = (m_fFreezeElapsed - m_fFreezeFrontDelay) / FREEZE_FRONT_FADE_TIME;
		if (fFront > 0.f)
			Draw_FreezeLayer(m_pFreezeFront, 0.5f, min(1.f, fFront));
	}

	Render_BuffIcons();
	Render_Effects();

	return S_OK;
}

f32_t CActor::Get_FreezeScale() const
{
	/* 얼음 이미지(가장 큰 덩어리 = 폭 165, 키 195)를 피격 박스보다 조금 크게: 키 1.18배, 폭 1.5배 중 큰 쪽 */
	return max(FREEZE_FIT_HEIGHT * m_tHurtBox.fHeight / FREEZE_IMAGE_HEIGHT, FREEZE_FIT_WIDTH * m_tHurtBox.fWidth / FREEZE_IMAGE_WIDTH);
}

void CActor::Draw_FreezeLayer(const EFFECT_DESC* pDesc, f32_t fSortOffset, f32_t fAlpha) const
{
	if (!pDesc || pDesc->Layers.empty())
		return;

	EFFECT_DESC Desc = *pDesc;
	const f32_t fScale = Get_FreezeScale();
	Desc.vScale = float2_t(Desc.vScale.x * fScale, Desc.vScale.y * fScale);

	float3_t vPosition = Get_Position();
	vPosition.x += m_tHurtBox.fOffsetX * m_fDir;

	CEffectPlayer::DRAW_OPTION Option;
	Option.ePlay = CEffectPlayer::PLAY::LOOP;		/* 여러 프레임이면 반복 (귀문반 소용돌이), 얼음은 한 프레임 */
	Option.fAlpha = fAlpha * m_fAlpha;
	Option.fSortOffset = fSortOffset;
	CEffectPlayer::Draw(Desc, vPosition, m_fDir, m_fFreezeElapsed, Option);
}

float4_t CActor::Get_SuperArmorColor() const
{
	/* 노랑 → 빨강(OUTLINE_HALF_PERIOD초) → 노랑. cos으로 양 끝에서 천천히 바뀌는 그라데이션 */
	const f32_t fT = (1.f - cosf(XM_PI * m_fOutlineTime / OUTLINE_HALF_PERIOD)) * 0.5f;
	const float4_t vYellow = { 1.f, 0.9f, 0.1f, 1.f };
	const float4_t vRed = { 1.f, 0.1f, 0.05f, 1.f };

	return float4_t(vYellow.x + (vRed.x - vYellow.x) * fT, vYellow.y + (vRed.y - vYellow.y) * fT,
		vYellow.z + (vRed.z - vYellow.z) * fT, 1.f);
}

uint32_t CActor::Get_NumFrames() const
{
	if (m_iShadowLayer >= m_SpriteComs.size())
		return 0;

	return m_SpriteComs[m_iShadowLayer]->Get_NumFrames();
}

float3_t CActor::Get_Position() const
{
	float3_t vPosition{};
	XMStoreFloat3(&vPosition, m_pTransformCom->Get_State(STATE::POSITION));

	return vPosition;
}

void CActor::Set_Position(const float3_t& vPosition)
{
	m_pTransformCom->Set_State(STATE::POSITION, XMVectorSet(vPosition.x, vPosition.y, vPosition.z, 1.f));
}

float2_t CActor::Get_FootScreenPos() const
{
	const float3_t vPosition = Get_Position();

	/* 떨림 중이면 2px씩 좌우로 (그리기 위치만. 피격 박스·판정 위치는 그대로) */
	f32_t fShakeX = 0.f;
	if (m_fJitterTime > 0.f)
		fShakeX = (static_cast<int32_t>(m_fJitterTime * 60.f) % 2) ? 2.f : -2.f;

	return float2_t(roundf(vPosition.x + fShakeX), roundf(vPosition.y - vPosition.z));
}

void CActor::Take_Hit(const HIT_REACTION& tReaction)
{
	if (!Is_Hittable())
		return;

	const bool_t wasAlive = Is_Alive();
	m_iHP = max(0, m_iHP - tReaction.iDamage);
	const bool_t isLethal = !Is_Alive();
	if (wasAlive)
		Play_Voice(isLethal ? m_tSounds.strDie : m_tSounds.strHurt, isLethal);

	Apply_HitStop(tReaction.fHitStop);

	m_fBlackoutTime = max(m_fBlackoutTime, tReaction.fBlackout);

	/* 빙결: 슈퍼아머여도 걸린다. 막타면 깨고 쓰러지게 */
	if (isLethal)
	{
		if (Is_Frozen())
			Break_Freeze();
	}
	else if (tReaction.fFreeze > 0.f)
	{
		if (!Is_Frozen())
		{
			m_fFreezeElapsed = 0.f;
			m_fFreezeFrontDelay = max(0.f, tReaction.fBlackout - FREEZE_FRONT_FADE_TIME * 0.5f);
		}
		m_fFreezeTime = max(m_fFreezeTime, tReaction.fFreeze);
		m_pFreezeBack = tReaction.pFreezeBack;
		m_pFreezeFront = tReaction.pFreezeFront;
		m_pFreezeBreak = tReaction.pFreezeBreak;
		m_strFreezeEffect = tReaction.strFreezeEffect;
	}

	/* 슈퍼아머: 하던 동작을 계속하고 떨지도 않는다 (원작과 같이 히트스톱·데미지만).
	   이미 반응 중이면 = 슈퍼아머가 꺼진 상태에서 맞은 것이므로 그대로 반응. 막타는 쓰러진다 */
	if (Is_SuperArmor() && !m_HitReaction.Is_Active() && !isLethal && !tReaction.isSuperHold)
		return;

	Start_Jitter(tReaction.fHitStop);

	m_fDir = -tReaction.fAttackerDir;
	Clear_Action();
	On_HitReactionStart();
	/* 빙결 중인 대상은 붙잡지 않는다 (데미지·띄우기만) */
	HIT_REACTION tApplied = tReaction;
	if (Is_Frozen())
		tApplied.fHold = 0.f;
	m_HitReaction.Apply(*this, tApplied, isLethal);
}

bool_t CActor::Update_HitReaction(f32_t fTimeDelta)
{
	const bool_t wasActive = m_HitReaction.Is_Active();
	const bool_t isActive = m_HitReaction.Update(*this, fTimeDelta);

	if (CHitReaction::STATE::DEAD == m_HitReaction.Get_State() && !m_isDeathNotified)
	{
		m_isDeathNotified = true;
		On_Death();
	}
	else if (wasActive && !isActive)
		On_HitReactionEnd();

	return isActive;
}

void CActor::ACTOR_SOUNDS::Read(const json_t& Json)
{
	if (!Json.contains("sounds") || !Json["sounds"].is_object())
		return;
	const json_t& Sounds = Json["sounds"];
	strHit = Sounds.value("hit", strHit);
	strHurt = Sounds.value("hurt", strHurt);
	strDie = Sounds.value("die", strDie);
}

void CActor::Play_SoundHere(const string& strTag, f32_t fVolume) const
{
	if (!strTag.empty())
		CGameInstance::Get().Play_Sound_At(strTag, Get_Position().x, fVolume);
}

void CActor::Play_Voice(const string& strTag, bool_t isForce)
{
	if (strTag.empty() || (!isForce && m_fVoiceTime > 0.f))
		return;
	m_fVoiceTime = VOICE_INTERVAL;
	Play_SoundHere(strTag);
}

void CActor::Revive()
{
	m_iHP = m_iMaxHP;
	m_isDeathNotified = false;
	m_fAlpha = 1.f;
	m_HitReaction.Reset();
	Clear_Action();

	float3_t vPosition = Get_Position();
	vPosition.z = 0.f;
	Set_Position(vPosition);

	On_HitReactionEnd();
}

void CActor::Set_Action(const string& strName, const ACTION_DESC* pDesc)
{
	m_pAction = pDesc;
	m_strAction = strName;
	m_HitRecords.clear();		/* 새 동작 = 새로 맞힐 수 있다 (콤보 다음 타가 같은 대상을 다시 때림) */
	m_EffectSpawned.assign(pDesc ? pDesc->Effects.size() : 0, false);
	m_ProjectileSpawned.assign(pDesc ? pDesc->Projectiles.size() : 0, false);
	m_SoundSpawned.assign(pDesc ? pDesc->Sounds.size() : 0, false);

	/* 버프를 거는 동작: 있으면 시간만 다시 채우고 개수는 유지 */
	if (pDesc && !pDesc->tBuff.strName.empty())
	{
		const BUFF_DESC& Desc = pDesc->tBuff;
		auto iter = find_if(m_Buffs.begin(), m_Buffs.end(), [&](const BUFF& Buff) { return Buff.strName == Desc.strName; });
		if (m_Buffs.end() == iter)
		{
			m_Buffs.push_back(BUFF{ Desc.strName, strName, Desc.fTime, 1, max(1u, Desc.iMax), m_pEffectTable->Find(Desc.strIcon), Desc.fGrow, 0.f, Desc.iIconStep });
		}
		else
			iter->fTime = Desc.fTime;
	}
}

void CActor::Start_CancelGhost()
{
	m_tCancelGhost.iFrame = m_pAnimatorCom->Get_Frame();
	m_tCancelGhost.vPivot = m_pAnimatorCom->Get_Pivot();
	m_tCancelGhost.vFootPos = Get_FootScreenPos();
	m_tCancelGhost.fDir = m_fDir;
	m_tCancelGhost.fSortY = Get_Position().y;
	m_tCancelGhost.fTime = 0.f;
}

const CActor::BUFF* CActor::Find_Buff(const string& strName) const
{
	for (auto& Buff : m_Buffs)
		if (Buff.strName == strName)
			return &Buff;
	return nullptr;
}

void CActor::Apply_NetBuffs(const NET_BUFF* pBuffs, uint32_t iCount)
{
	vector<BUFF> Buffs;
	for (uint32_t i = 0; i < iCount; ++i)
	{
		const string strAction = Read_Name(pBuffs[i].szAction, sizeof(pBuffs[i].szAction));
		const ACTION_DESC* pDesc = strAction.empty() ? nullptr : Find_Action(strAction);
		if (!pDesc || pDesc->tBuff.strName.empty())
			continue;		/* 빈 칸이거나 모르는 동작(데이터 버전이 다름) */

		const BUFF_DESC& Desc = pDesc->tBuff;
		auto iter = find_if(m_Buffs.begin(), m_Buffs.end(), [&](const BUFF& Buff) { return Buff.strName == Desc.strName; });
		BUFF Buff = m_Buffs.end() != iter ? *iter
			: BUFF{ Desc.strName, strAction, 0.f, 1, max(1u, Desc.iMax), m_pEffectTable->Find(Desc.strIcon), 0.f, 0.f, Desc.iIconStep };
		Buff.iStacks = clamp<uint32_t>(pBuffs[i].iStacks, 1u, Buff.iMax);
		Buff.fTime = pBuffs[i].iTimeDs / 10.f;
		Buff.fGrow = 0.f;		/* 개수는 보낸 쪽 값만 따른다 (여기서도 늘리면 받은 값과 엇갈려 문양이 깜빡임) */
		Buffs.push_back(std::move(Buff));
	}
	m_Buffs = std::move(Buffs);
}

void CActor::Render_BuffIcons() const
{
	/* 머리 위(피격 박스 위)에서 문양들이 바닥과 같은 기울기의 타원을 그리며 공전. 뒤쪽 반은 캐릭터 뒤, 앞쪽 반은 앞 */
	const float3_t vPosition = Get_Position();
	for (auto& Buff : m_Buffs)
	{
		if (!Buff.pIcon)
			continue;

		for (uint32_t i = 0; i < Buff.iStacks; ++i)
		{
			const f32_t fAngle = XMConvertToRadians(m_fBuffTime * BUFF_ICON_SPEED + 360.f * i / Buff.iStacks);
			const f32_t fDepth = sinf(fAngle);

			float3_t vIcon = vPosition;
			vIcon.x += m_tHurtBox.fOffsetX * m_fDir + BUFF_ICON_ORBIT_X * cosf(fAngle);
			vIcon.z += m_tHurtBox.fHeight * m_HitReaction.Get_HurtHeightScale() + BUFF_ICON_HEIGHT - BUFF_ICON_ORBIT_Y * fDepth;

			CEffectPlayer::DRAW_OPTION Option;
			Option.ePlay = CEffectPlayer::PLAY::LOOP;
			Option.fAlpha = m_fAlpha * min(1.f, Buff.fTime / 0.5f);
			Option.fSortOffset = fDepth >= 0.f ? 0.5f : -0.5f;
			Option.iFrameOffset = i * Buff.iIconStep;
			CEffectPlayer::Draw(*Buff.pIcon, vIcon, 1.f, m_fBuffTime, Option);
		}
	}
}

bool_t CActor::Pop_CameraShake(f32_t& fStrength, f32_t& fTime)
{
	if (m_fShakeStrength <= 0.f)
		return false;

	fStrength = m_fShakeStrength;
	fTime = m_fShakeTime;
	m_fShakeStrength = m_fShakeTime = 0.f;
	return true;
}

void CActor::Load_Effects(const string& strName, uint32_t iSheetLevel)
{
	auto pTable = make_shared<CEffectTable>();
	if (FAILED(pTable->Load(TEXT("../Resources/Data/") + To_Wide(strName) + TEXT("_effects.json"), iSheetLevel, strName)))
		pTable->Get_Effects().clear();
	m_pEffectTable = pTable;
}

void CActor::Spawn_ActionEffects()
{
	if (!m_pAction)
		return;

	/* 클립 시간으로 비교: 그 프레임 시작 시각 + delay에 도달하면 (hold로 길게 머무는 프레임 안에서도 시점을 나눌 수 있다) */
	const f32_t fClipTime = m_pAnimatorCom->Get_ClipTime();

	for (size_t i = 0; i < m_pAction->Effects.size() && i < m_EffectSpawned.size(); ++i)
	{
		const EFFECT_REF& Ref = m_pAction->Effects[i];
		if (m_EffectSpawned[i] || fClipTime < m_pAnimatorCom->Get_FrameStartTime(Ref.iFrame) + Ref.fDelay)
			continue;

		m_EffectSpawned[i] = true;
		if (!Ref.strBuff.empty() && !Find_Buff(Ref.strBuff))
			continue;
		const EFFECT_DESC* pEffect = m_pEffectTable->Find(Ref.strName);
		m_Effects.Spawn(pEffect, Get_Position(), m_fDir);

		if (pEffect && pEffect->fShakeStrength > m_fShakeStrength)
		{
			m_fShakeStrength = pEffect->fShakeStrength;
			m_fShakeTime = pEffect->fShakeTime;
		}
	}

	/* 소리: 같은 시점 규칙 (휘두르는 소리·기합). 원격 플레이어·꼭두각시 몬스터도 같은 함수라 자동으로 들린다 */
	for (size_t i = 0; i < m_pAction->Sounds.size() && i < m_SoundSpawned.size(); ++i)
	{
		const EFFECT_REF& Ref = m_pAction->Sounds[i];
		if (m_SoundSpawned[i] || fClipTime < m_pAnimatorCom->Get_FrameStartTime(Ref.iFrame) + Ref.fDelay)
			continue;

		m_SoundSpawned[i] = true;
		if (Ref.strBuff.empty() || Find_Buff(Ref.strBuff))
			Play_SoundHere(Ref.strName);
	}

	/* 투사체: 같은 방식으로 시점에 도달하면 발밑에서 쏜다 (그림 기준점이 발밑 → 날아가는 높이는 기준점으로 정함) */
	for (size_t i = 0; i < m_pAction->Projectiles.size() && i < m_ProjectileSpawned.size(); ++i)
	{
		const EFFECT_REF& Ref = m_pAction->Projectiles[i];
		if (m_ProjectileSpawned[i] || fClipTime < m_pAnimatorCom->Get_FrameStartTime(Ref.iFrame) + Ref.fDelay)
			continue;

		m_ProjectileSpawned[i] = true;
		if (!Ref.strBuff.empty() && !Find_Buff(Ref.strBuff))	/* 버프 조건: 걸려 있을 때만 나간다 */
			continue;
		const ACTION_DESC* pProjectile = Find_Action(Ref.strName);
		if (!pProjectile || pProjectile->tProjectile.strEffect.empty())
			continue;

		m_Effects.Spawn_Projectile(m_pEffectTable->Find(pProjectile->tProjectile.strEffect), Ref.strName, pProjectile, Get_Position(), m_fDir);
	}
}

void CActor::Clear_Action()
{
	m_pAction = nullptr;
	m_strAction.clear();
}

BOX3 CActor::Make_HitBox(const HIT_DESC& Hit, const float3_t& vPosition, f32_t fDir)
{
	/* 앞쪽 거리를 방향에 맞춰 x로 바꾼다. 왼쪽이면 [가까운, 먼]이 뒤집히므로 min/max를 다시 고른다 */
	const f32_t fA = vPosition.x + Hit.fX[0] * fDir;
	const f32_t fB = vPosition.x + Hit.fX[1] * fDir;

	BOX3 Box{};
	Box.vMin = float3_t(min(fA, fB), vPosition.y - Hit.fDepth * 0.5f, vPosition.z + Hit.fZ[0]);
	Box.vMax = float3_t(max(fA, fB), vPosition.y + Hit.fDepth * 0.5f, vPosition.z + Hit.fZ[1]);

	return Box;
}

bool_t CActor::Hit_Intersects(const HIT_DESC& Hit, const BOX3& AttackBox, const BOX3& Target)
{
	if (HIT_SHAPE::ELLIPSE == Hit.eShape)
		return ELLIPSE3::Inscribed(AttackBox).Intersects(Target);

	return AttackBox.Intersects(Target);
}

bool_t CActor::Is_HitActive(const HIT_DESC& Hit) const
{
	const int32_t iFrame = static_cast<int32_t>(m_pAnimatorCom->Get_LocalFrame());

	return iFrame >= Hit.iFrameFrom && iFrame <= Hit.iFrameTo;
}

void CActor::Check_Hits(const vector<shared_ptr<CActor>>& Targets, vector<HIT_EVENT>& Out)
{
	Check_ProjectileHits(Targets, Out);

	if (!m_pAction)
		return;

	const uint32_t iFrame = m_pAnimatorCom->Get_LocalFrame();

	for (uint32_t iHit = 0; iHit < static_cast<uint32_t>(m_pAction->Hits.size()); ++iHit)
	{
		const HIT_DESC& Hit = m_pAction->Hits[iHit];
		if (!Is_HitActive(Hit))
			continue;

		for (auto& pTarget : Targets)
		{
			if (!pTarget || pTarget.get() == this || !pTarget->Is_Hittable())
				continue;

			const pair<uint32_t, const CActor*> Record = { iHit, pTarget.get() };
			if (m_HitRecords.end() != find(m_HitRecords.begin(), m_HitRecords.end(), Record))
				continue;

			if (!Hit_Intersects(Hit, Make_HitBox(Hit), pTarget->Get_HurtBox()))
				continue;

			m_HitRecords.push_back(Record);
			Out.push_back(HIT_EVENT{ this, pTarget.get(), m_strAction, iHit, iFrame, Hit.fStun, Hit.fHitStop, Hit.fPush, Hit.fLaunch, Hit.iDamage, m_fDir, false, &Hit });
		}
	}
}

void CActor::Check_ProjectileHits(const vector<shared_ptr<CActor>>& Targets, vector<HIT_EVENT>& Out)
{
	/* 끝난 투사체 자리에 end 투사체를 잇는다 (귀문반 구체 → 폭발). 이어 붙인 것은 이번 프레임부터 판정 */
	for (const auto& Ended : m_Effects.Get_EndedProjectiles())
	{
		const string& strEnd = Ended.pProjectile->tProjectile.strEnd;
		if (const ACTION_DESC* pEnd = Find_Action(strEnd))
			m_Effects.Spawn_Projectile(m_pEffectTable->Find(pEnd->tProjectile.strEffect), strEnd, pEnd, Ended.vPosition, Ended.fDir);
	}

	/* 투사체: hit 구간 = 생기고 나서 지난 이펙트 프레임. 같은 hit은 투사체마다 대상당 1회 (관통: 여러 대상을 차례로 맞힌다).
	   interval이 있으면 그 간격마다 다시 맞힌다 (다단히트). 처음 맞히면 contact_speed·contact_life로 바뀐다 */
	for (auto& Instance : m_Effects.Get_Instances())
	{
		if (!Instance.Is_Projectile())
			continue;

		const int32_t iStep = static_cast<int32_t>(Instance.Get_Step());
		const auto& Hits = Instance.pProjectile->Hits;

		for (uint32_t iHit = 0; iHit < static_cast<uint32_t>(Hits.size()); ++iHit)
		{
			const HIT_DESC& Hit = Hits[iHit];
			if (iStep < Hit.iFrameFrom || iStep > Hit.iFrameTo)
				continue;

			const BOX3 AttackBox = Make_HitBox(Hit, Instance.vPosition, Instance.fDir);

			for (auto& pTarget : Targets)
			{
				if (!pTarget || pTarget.get() == this || !pTarget->Is_Hittable())
					continue;

				auto iter = find_if(Instance.HitRecords.begin(), Instance.HitRecords.end(),
					[&](const CEffectPlayer::INSTANCE::HIT_RECORD& Rec) { return Rec.iHit == iHit && Rec.pTarget == pTarget.get(); });
				if (Instance.HitRecords.end() != iter && (Hit.fInterval <= 0.f || Instance.fTime - iter->fTime < Hit.fInterval))
					continue;

				if (!Hit_Intersects(Hit, AttackBox, pTarget->Get_HurtBox()))
					continue;

				if (Instance.HitRecords.end() != iter)
					iter->fTime = Instance.fTime;
				else
					Instance.HitRecords.push_back({ iHit, pTarget.get(), Instance.fTime });

				if (!Instance.isContact)
				{
					Instance.isContact = true;
					const PROJECTILE_DESC& Proj = Instance.pProjectile->tProjectile;
					if (Proj.fContactSpeed >= 0.f)
						Instance.fSpeed = Proj.fContactSpeed;
					if (Proj.fContactLife >= 0.f)
						Instance.fLife = Instance.fTime + Proj.fContactLife;
				}

				Out.push_back(HIT_EVENT{ this, pTarget.get(), Instance.strProjectile, iHit, static_cast<uint32_t>(iStep),
					Hit.fStun, Hit.fHitStop, Hit.fPush, Hit.fLaunch, Hit.iDamage, Instance.fDir, true, &Hit });
			}
		}
	}
}

void CActor::Apply_NetStatus(int32_t iHP, f32_t fFreeze, f32_t fBlackout, const EFFECT_DESC* pBack, const EFFECT_DESC* pFront,
	const EFFECT_DESC* pBreak, const string& strFreezeEffect)
{
	/* 꼭두각시: 맞은 것은 HP가 줄어든 것으로 안다 (내가 예측해서 이미 소리를 냈으면 목소리 간격에 걸려 안 겹침) */
	if (Is_Alive() && iHP < m_iHP)
		Play_Voice(iHP <= 0 ? m_tSounds.strDie : m_tSounds.strHurt, iHP <= 0);
	m_iHP = iHP;
	m_fBlackoutTime = fBlackout;

	if (fFreeze > 0.f)
	{
		if (!Is_Frozen())		/* 새로 얼음: Take_Hit과 같은 시작 처리 */
		{
			m_fFreezeElapsed = 0.f;
			m_fFreezeFrontDelay = max(0.f, fBlackout - FREEZE_FRONT_FADE_TIME * 0.5f);
		}
		m_fFreezeTime = fFreeze;
		m_pFreezeBack = pBack;
		m_pFreezeFront = pFront;
		m_pFreezeBreak = pBreak;
		m_strFreezeEffect = strFreezeEffect;
	}
	else if (Is_Frozen())
		Break_Freeze();
}

void CActor::Break_Freeze()
{
	m_fFreezeTime = 0.f;
	if (m_pFreezeBreak)
	{
		/* 얼음과 같은 배율로 줄인 사본을 내가 들고 있다 (이펙트 인스턴스가 이 주소를 가리킨다. 내 이펙트라 나보다 오래 살지 않음) */
		m_FreezeBreakDesc = *m_pFreezeBreak;
		const f32_t fScale = Get_FreezeScale();
		m_FreezeBreakDesc.vScale = float2_t(m_FreezeBreakDesc.vScale.x * fScale, m_FreezeBreakDesc.vScale.y * fScale);

		float3_t vPosition = Get_Position();
		vPosition.x += m_tHurtBox.fOffsetX * m_fDir;
		m_Effects.Spawn(&m_FreezeBreakDesc, vPosition, m_fDir);
	}
}

bool_t CActor::Update_HitStop(f32_t fTimeDelta)
{
	/* 빙결 중에는 히트스톱처럼 전부 멈춘다 (맞은 반응은 풀린 뒤에 이어진다) */
	if (m_fFreezeTime > 0.f)
	{
		m_fFreezeTime -= fTimeDelta;
		m_fHitStop = max(0.f, m_fHitStop - fTimeDelta);
		if (m_fFreezeTime <= 0.f)
			Break_Freeze();
		return true;
	}

	if (m_fHitStop <= 0.f)
		return false;

	m_fHitStop -= fTimeDelta;
	if (m_fHitStop <= 0.f)
		m_fHitStop = 0.f;

	return true;
}

float2_t CActor::Get_HeadTop() const
{
	const float3_t vPosition = Get_Position();
	const f32_t fForward = (m_tHead.fHeight > 0.f) ? m_tHead.fForward : m_tHurtBox.fOffsetX;
	const f32_t fHeight = (m_tHead.fHeight > 0.f) ? m_tHead.fHeight : m_tHurtBox.fHeight * m_HitReaction.Get_HurtHeightScale();
	return float2_t(vPosition.x + fForward * m_fDir, vPosition.y - vPosition.z - fHeight);
}

BOX3 CActor::Get_HurtBox() const
{
	const float3_t vPosition = Get_Position();
	const f32_t fCenterX = vPosition.x + m_tHurtBox.fOffsetX * m_fDir;

	BOX3 Box{};
	Box.vMin = float3_t(fCenterX - m_tHurtBox.fWidth * 0.5f, vPosition.y - m_tHurtBox.fDepth * 0.5f, vPosition.z);
	Box.vMax = float3_t(fCenterX + m_tHurtBox.fWidth * 0.5f, vPosition.y + m_tHurtBox.fDepth * 0.5f, vPosition.z + m_tHurtBox.fHeight * m_HitReaction.Get_HurtHeightScale());

	return Box;
}

HRESULT CActor::Add_SpriteLayer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, const wstring_t& strComponentTag)
{
	shared_ptr<CSpriteSheet> pSpriteCom = { nullptr };

	if (FAILED(__super::Add_Component(iPrototypeLevelIndex, strPrototypeTag, strComponentTag, pSpriteCom)))
		return E_FAIL;

	m_SpriteComs.push_back(pSpriteCom);

	return S_OK;
}

HRESULT CActor::Add_Animator(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag)
{
	return __super::Add_Component(iPrototypeLevelIndex, strPrototypeTag, TEXT("Com_Animator"), m_pAnimatorCom);
}
