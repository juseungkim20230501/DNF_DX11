#include "Player.h"

#include "GameInstance.h"

static const tchar_t* QUICKSLOT_FILE_PATH = TEXT("../Resources/Data/quickslot.json");
static const char* FIRST_ATTACK = "attack1";		/* 평타 콤보의 시작 동작 이름 (동작 표 규칙) */
static const char* AIR_ATTACK = "jump_attack";	/* 점프 중 평타 = 공중베기 (동작 표 규칙) */

CPlayer::CPlayer(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CActor { pDevice, pContext }
{
	fill(begin(m_fBufferedTime), end(m_fBufferedTime), -1.f);
}

CPlayer::~CPlayer()
{
}

HRESULT CPlayer::Initialize_Prototype()
{
	/* 직업 데이터는 원본이 한 번만 읽는다. 복제본(로컬·원격 플레이어)은 표를 공유하므로
	   게임 도중 원격 플레이어가 생겨도 파일을 읽지 않는다 (시트도 로더가 먼저 등록해 둠) */
	const string strJob = Get_JobName();

	/* 동작 표: Resources/Data/<직업>_actions.json */
	const wstring_t strActionPath = TEXT("../Resources/Data/") + To_Wide(strJob) + TEXT("_actions.json");
	if (FAILED(m_pActionTable->Load(strActionPath.c_str())))
	{
		MSG_BOX("Failed to Load : <job>_actions.json");
		return E_FAIL;
	}

	/* 직업 능력치·소리: Resources/Data/<직업>.json (없으면 기본값) */
	json_t Json;
	if (Json_Load("../Resources/Data/" + strJob + ".json", Json, true))
	{
		m_iJobMaxHP = max(1, Json.value("max_hp", m_iJobMaxHP));
		m_tSounds.Read(Json);
		if (Json.contains("sounds") && Json["sounds"].is_object())
		{
			m_strJumpVoice = Json["sounds"].value("jump", string());
			m_strCooltimeVoice = Json["sounds"].value("cooltime", string());
		}
	}

	/* 이펙트 표: Resources/Data/<직업>_effects.json (없으면 이펙트 없이 동작). 플레이어 시트는 STATIC */
	Load_Effects(strJob, ETOUI(LEVEL::STATIC));

	return S_OK;
}

HRESULT CPlayer::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (pArg)
	{
		auto pDesc = static_cast<PLAYER_DESC*>(pArg);
		m_iPlayerID = pDesc->iPlayerID;
		m_isLocal = pDesc->isLocal;
	}

	if (FAILED(Ready_Job_Components()))
		return E_FAIL;

	/* 퀵슬롯 배치는 로컬 설정. 파일이 없으면 빈 슬롯으로 시작 */
	if (m_isLocal)
		m_QuickSlot.Load(QUICKSLOT_FILE_PATH, Get_JobName());

	Set_MaxHP(m_iJobMaxHP);
	m_pAnimatorCom->Play("idle");

	return S_OK;
}

void CPlayer::Priority_Update(f32_t fTimeDelta)
{
}

void CPlayer::Update(f32_t fTimeDelta)
{
	/* 원격 플레이어: 레벨이 Apply_NetPose로 위치·애니메이션을 넣어 준다. 여기서는 아무것도 계산하지 않는다 */
	if (!m_isLocal)
		return;

	/* 미리보기: 고른 클립만 재생. 일시정지·한 프레임씩은 애니메이터가 처리 */
	if (m_isPreview)
	{
		m_pAnimatorCom->Update(fTimeDelta);

		if (m_isPreviewRepeat && m_pAnimatorCom->Is_Finished())
			m_pAnimatorCom->Play(m_pAnimatorCom->Get_ClipName(), true);
		return;
	}

	/* 히트스톱: 시뮬레이션은 멈추지만 입력은 계속 받아 선입력 버퍼에 넣는다 (멈춘 동안 누른 다음 타가 사라지지 않게).
	   시간(m_fTimeAcc)도 멈추므로 버퍼에 있던 입력이 히트스톱 동안 만료되지 않는다 */
	if (Update_HitStop(fTimeDelta))
	{
		Buffer_Input(Gather_Input());
		return;
	}

	m_fTimeAcc += fTimeDelta;

	/* 이펙트도 히트스톱 동안은 멈춘다 (위에서 return) */
	m_Effects.Update(fTimeDelta);
	Update_Cooldowns(fTimeDelta);

	/* 피격 반응 중: 입력·이동·동작 없음 (반응이 위치·클립을 직접 바꾼다) */
	if (Update_HitReaction(fTimeDelta))
	{
		m_pAnimatorCom->Update(fTimeDelta);
		return;
	}

	const PLAYER_INPUT tInput = Gather_Input();
	Buffer_Input(tInput);

	/* 1) 동작 시작·캔슬 결정 (차지 놓기 > 백스텝 > 스킬 > 평타) */
	Update_Charge(tInput, fTimeDelta);
	Update_Action(tInput);
	Update_Job(tInput, fTimeDelta);

	/* 2) 이동: 동작 중이면 동작 데이터의 이동, 아니면 방향키 */
	if (STATE::ACTION == m_eState && !(m_pAction && m_pAction->isAir))
		Move_By_Action(fTimeDelta);
	else
		Move(tInput, fTimeDelta);		/* 공중 동작도 점프처럼 방향키로 움직인다 (공중이라 방향 전환·점프·상태 변경은 안 함) */

	Update_Physics(fTimeDelta);
	Update_Animation();

	m_pAnimatorCom->Update(fTimeDelta);
	Spawn_ActionEffects();

	/* 3) 동작 끝: 클립이 끝나고 바닥에 내려와 있으면 (백스텝처럼 뜨는 동작은 착지까지 기다린다) */
	/* 공중 동작이 공중에서 끝남 → 다시 점프 상태(떨어지는 자세). 아직 높으면 한 번 더 쓸 수 있다 */
	if (STATE::ACTION == m_eState && m_pAction && m_pAction->isAir && m_pAnimatorCom->Is_Finished() && !Is_OnGround())
	{
		Clear_Action();
		m_eState = STATE::JUMP;
		m_pAnimatorCom->Play("fall", true);
	}

	if (STATE::ACTION == m_eState && m_pAnimatorCom->Is_Finished() && Is_OnGround())
	{
		/* 여러 단계 동작: 다음 단계로 (예: 부동명왕진 시전 → 역재생) */
		const string strThen = m_pAction ? m_pAction->strThen : string();
		if (strThen.empty() || !Start_Action(strThen))
			End_Action();
	}
}

HRESULT CPlayer::Render()
{
	/* 몸 → 이펙트 (CActor::Render가 Render_Effects를 부른다) */
	return __super::Render();
}

void CPlayer::Render_Effects() const
{
	if (m_isPreview)
		Render_PreviewEffects();
	else
		m_Effects.Render();
}

void CPlayer::Render_PreviewEffects() const
{
	/* 미리보기는 인스턴스 없이 클립 시간으로 바로 그린다 → 일시정지·한 프레임씩 넘기기에서도 몸과 이펙트가 같이 움직인다 */
	const ACTION_DESC* pAction = Get_ShownAction();
	const f32_t fClipFps = m_pAnimatorCom->Get_ClipFps();
	if (!pAction || fClipFps <= 0.f)
		return;

	const f32_t fClipTime = m_pAnimatorCom->Get_ClipTime();

	for (auto& Ref : pAction->Effects)
	{
		const EFFECT_DESC* pEffect = m_pEffectTable->Find(Ref.strName);
		if (pEffect)
			CEffectPlayer::Draw(*pEffect, Get_Position(), m_fDir, fClipTime - m_pAnimatorCom->Get_FrameStartTime(Ref.iFrame) - Ref.fDelay);
	}
}

HRESULT CPlayer::Save_QuickSlot() const
{
	return m_QuickSlot.Save(QUICKSLOT_FILE_PATH, Get_JobName());
}

bool_t CPlayer::Can_Cancel(CANCEL eCancel) const
{
	/* 동작 중이 아니면: 바닥에 서 있을 때 무엇이든 시작 가능 (공중 동작은 이후 단계) */
	if (STATE::ACTION != m_eState)
		return Is_OnGround();

	if (!m_pAction)
		return false;

	/* 동작 중이면: 동작 표에 적힌 프레임부터 그 종류로 끊을 수 있다 */
	const int32_t iFrom = m_pAction->iCancelFrom[ETOUI(eCancel)];

	return iFrom >= 0 && static_cast<int32_t>(m_pAnimatorCom->Get_LocalFrame()) >= iFrom;
}

const ACTION_DESC* CPlayer::Get_ShownAction() const
{
	if (!m_isPreview)
		return m_pAction;

	for (auto& [strName, Desc] : m_pActionTable->Get_Actions())
	{
		if (Desc.strClip == m_pAnimatorCom->Get_ClipName())
			return &Desc;
	}

	return nullptr;
}

bool_t CPlayer::Is_Buffered(ACTION eAction) const
{
	const f32_t fTime = m_fBufferedTime[ETOUI(eAction)];

	return fTime >= 0.f && m_fTimeAcc - fTime <= INPUT_BUFFER_TIME;
}

f32_t CPlayer::Get_Cooldown(const string& strSkillID) const
{
	auto iter = m_Cooldowns.find(strSkillID);

	return m_Cooldowns.end() == iter ? 0.f : iter->second;
}

bool_t CPlayer::Use_Skill(const string& strSkillID)
{
	const ACTION_DESC* pDesc = m_pActionTable->Find(strSkillID);
	if (!pDesc || !pDesc->isSkill)
		return false;

	return Start_Action(strSkillID, true);
}

bool_t CPlayer::Start_Action(const string& strName, bool_t isCancel)
{
	const ACTION_DESC* pDesc = m_pActionTable->Find(strName);
	if (!pDesc || !m_pAnimatorCom->Find_Clip(pDesc->strClip))
		return false;

	/* 입력으로 하던 동작을 끊었다 (스킬·백스텝) → 끊긴 자세를 흰 잔상으로 남긴다.
	   then·차지 release처럼 이어지는 단계는 isCancel false */
	if (isCancel && STATE::ACTION == m_eState && m_pAction && !m_isPreview)
		Start_CancelGhost();

	Set_Action(strName, pDesc);
	m_eState = STATE::ACTION;

	/* 네트워크로 알릴 동작 (미리보기는 개발 도구라 안 보냄). isCancel은 받는 쪽 잔상용 */
	if (m_isLocal && !m_isPreview)
		m_StartedActions.push_back({ strName, isCancel && m_pAction != nullptr });
	m_isDashing = false;
	m_fChargeTime = 0.f;
	if (pDesc->strChargeRelease.empty())
		m_eChargeKey = ACTION::END;		/* 차지 동작이 아니면 잡고 있던 키를 잊는다 (스킬 시작 키는 Try_Skill_From_Slots가 먼저 정함) */

	m_pAnimatorCom->Play(pDesc->strClip, true);

	if (pDesc->fJumpPower > 0.f)
		m_fVelocityZ = pDesc->fJumpPower;

	if (pDesc->isSkill && pDesc->fCooldown > 0.f)
		m_Cooldowns[strName] = pDesc->fCooldown;

	On_ActionStart(strName);

	return true;
}

void CPlayer::End_Action()
{
	if (STATE::ACTION != m_eState)
		return;

	Clear_Action();
	m_eState = STATE::IDLE;
}

void CPlayer::Set_Preview(bool_t isPreview)
{
	if (m_isPreview == isPreview)
		return;

	m_isPreview = isPreview;
	Reset_Motion();
	m_Effects.Clear();

	/* 끄면 그 자리에서 대기로 돌아간다 */
	if (!m_isPreview)
		m_pAnimatorCom->Play("idle", true);
}

void CPlayer::On_HitReactionStart()
{
	/* 동작은 CActor가 이미 끊었다. 점프·대시·선입력도 버린다 (높이는 피격 반응이 이어받는다) */
	m_eState = STATE::IDLE;
	m_isDashing = false;
	m_fVelocityZ = 0.f;
	fill(begin(m_fBufferedTime), end(m_fBufferedTime), -1.f);
}

void CPlayer::On_HitReactionEnd()
{
	m_eState = STATE::IDLE;
	m_pAnimatorCom->Play("idle", true);
}

void CPlayer::Teleport(const float3_t& vPosition, f32_t fDir)
{
	Reset_Motion();
	m_HitReaction.Reset();
	m_fHitStop = 0.f;
	m_Effects.Clear();
	Set_Position(vPosition);
	m_fDir = fDir;
	m_pAnimatorCom->Play("idle", true);
}

void CPlayer::Reset_Motion()
{
	/* 진행 중이던 동작·점프·대시·선입력을 모두 버리고 바닥에 세운다 */
	Clear_Action();
	m_eState = STATE::IDLE;
	m_isDashing = false;
	m_fVelocityZ = 0.f;
	fill(begin(m_fBufferedTime), end(m_fBufferedTime), -1.f);

	float3_t vPosition = Get_Position();
	vPosition.z = 0.f;
	Set_Position(vPosition);
}

void CPlayer::Apply_NetPose(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable)
{
	if (m_isLocal)
		return;

	m_isNetHittable = isHittable;
	Set_Position(vPos);
	m_fDir = fDir;

	/* 같은 클립이면 Play는 아무것도 안 하고, 다른 클립이면 처음부터 → 바로 Seek으로 받은 시간에 맞춘다 */
	m_pAnimatorCom->Play(strClip);
	m_pAnimatorCom->Seek(fClipTime);
}

void CPlayer::Apply_NetAction(const string& strAction, bool_t isCancel)
{
	if (m_isLocal)
		return;

	const ACTION_DESC* pDesc = m_pActionTable->Find(strAction);
	if (!pDesc)
		return;		/* 데이터가 다른 버전이면 모르는 동작이 올 수 있다 → 무시 (위치·애니메이션은 STATE로 계속 보임) */

	/* 끊긴 자세 잔상: 아직 이전 클립이 보이는 순간이라 끊긴 자세가 그대로 남는다 */
	if (isCancel && m_pAction)
		Start_CancelGhost();

	Set_Action(strAction, pDesc);		/* 이펙트 생성 기록·버프가 여기서 처리된다 */
	m_isNetClipSeen = false;
	m_fNetActionWait = 0.f;
}

void CPlayer::Update_Remote(f32_t fTimeDelta)
{
	if (m_isLocal)
		return;

	m_Effects.Update(fTimeDelta);

	if (!m_pAction)
		return;

	/* 동작 이펙트는 "지금 클립이 그 동작의 클립일 때"만 클립 시간으로 생성한다.
	   ACTION은 동작 시작 순간, STATE는 0.05초마다라서 동작을 건 직후 잠깐은 아직 이전 클립이 보일 수 있다.
	   그때 이전 클립의 시간으로 비교하면 이펙트가 한꺼번에 미리 나와 버린다 */
	if (m_pAnimatorCom->Get_ClipName() == m_pAction->strClip)
	{
		m_isNetClipSeen = true;
		Spawn_ActionEffects();
		return;
	}

	/* 클립이 바뀌었다 = 상대 쪽에서 동작이 끝났다 (idle·피격 등). 아직 새 클립을 기다리는 중이면 최대 0.5초만 기다림 */
	m_fNetActionWait += fTimeDelta;
	if (m_isNetClipSeen || m_fNetActionWait > 0.5f)
		Clear_Action();
}

PLAYER_INPUT CPlayer::Gather_Input() const
{
	/* 원격 플레이어는 키보드를 읽지 않는다. UI 창이 열려 있으면 로컬도 안 읽는다 */
	if (!m_isLocal || 0 != m_iInputBlock)
		return PLAYER_INPUT{};

	return m_KeyConfig.Build();
}

void CPlayer::Buffer_Input(const PLAYER_INPUT& tInput)
{
	for (uint32_t i = 0; i < ETOUI(ACTION::END); ++i)
	{
		if (tInput.Is_Pressed(static_cast<ACTION>(i)))
			m_fBufferedTime[i] = m_fTimeAcc;
	}
}

void CPlayer::Update_Cooldowns(f32_t fTimeDelta)
{
	for (auto iter = m_Cooldowns.begin(); iter != m_Cooldowns.end();)
	{
		iter->second -= fTimeDelta;

		if (iter->second <= 0.f)
			iter = m_Cooldowns.erase(iter);
		else
			++iter;
	}
}

void CPlayer::Update_Action(const PLAYER_INPUT& tInput)
{
	/* 1) 백스텝: 바라보는 방향의 반대로 물러난다 (방향 전환 없음) */
	if (Is_Buffered(ACTION::BACKSTEP) && Can_Cancel(CANCEL::BACKSTEP))
	{
		if (Start_Action("backstep", true))
		{
			Consume(ACTION::BACKSTEP);
			return;
		}
	}

	/* 2) 스킬: 시작할 때 누르고 있는 좌우 방향으로 돌아선다 */
	if (Try_Skill_From_Slots())
		return;

	/* 3-1) 공중베기: 점프 중(동작 없이 떠 있음)에 평타 → 공중 동작. 끝나고 아직 떠 있으면 다시 쓸 수 있다 */
	if (Is_Buffered(ACTION::ATTACK) && STATE::JUMP == m_eState && !Is_OnGround())
	{
		if (Start_Action(AIR_ATTACK))
			Consume(ACTION::ATTACK);
		return;
	}

	/* 3) 평타: 동작 중이면 다음 콤보, 아니면 1타부터 */
	if (Is_Buffered(ACTION::ATTACK) && Can_Cancel(CANCEL::COMBO))
	{
		const string strNext = (STATE::ACTION == m_eState) ? m_pAction->strNext : string(FIRST_ATTACK);
		if (strNext.empty())
			return;

		Turn_By_Input(tInput);
		if (Start_Action(strNext))	/* 콤보 다음 타는 잔상 없음 (평타마다 번쩍이지 않게) */
			Consume(ACTION::ATTACK);
	}
}

void CPlayer::Update_Charge(const PLAYER_INPUT& tInput, f32_t fTimeDelta)
{
	/* 누르고 있기: 시작한 키를 떼거나 최대 시간이 지나면 release 동작으로 (캔슬 시점과 무관하게 바로) */
	if (STATE::ACTION != m_eState || !m_pAction || m_pAction->strChargeRelease.empty())
		return;

	m_fChargeTime += fTimeDelta;

	const bool_t isHeld = (ACTION::END != m_eChargeKey) && tInput.Is_Held(m_eChargeKey);
	if (isHeld && m_fChargeTime < m_pAction->fChargeMax)
		return;

	const string strRelease = m_pAction->strChargeRelease;
	if (!Start_Action(strRelease))
		End_Action();
}

bool_t CPlayer::Try_Skill_From_Slots()
{
	for (uint32_t i = 0; i < QUICKSLOT_COUNT; ++i)
	{
		const ACTION eSlot = static_cast<ACTION>(ETOUI(ACTION::SLOT_0) + i);
		if (!Is_Buffered(eSlot))
			continue;

		const string& strSkillID = m_QuickSlot.Get_Skill(i);
		m_strLastSkillRequest = strSkillID.empty() ? string("slot ") + to_string(i) : strSkillID;

		/* 지금도 나중에도 못 쓰는 요청은 바로 버린다 */
		if (strSkillID.empty())				{ m_eLastSkillResult = SKILL_RESULT::EMPTY_SLOT;	Consume(eSlot); continue; }
		if (!m_isSkillEnabled)				{ m_eLastSkillResult = SKILL_RESULT::DISABLED;		Consume(eSlot); continue; }
		if (Get_Cooldown(strSkillID) > 0.f)
		{
			/* 쿨타임 중인 스킬을 누르면 캐릭터가 짧게 떤다 (못 쓴다는 표시. 동작·입력은 그대로) */
			m_eLastSkillResult = SKILL_RESULT::COOLDOWN;
			Start_Jitter(COOLDOWN_JITTER_TIME);
			Play_Voice(m_strCooltimeVoice);
			Consume(eSlot);
			continue;
		}

		/* 캔슬 시점 전이면 버퍼에 남겨 두고 기다린다 (선입력) */
		if (!Can_Cancel(CANCEL::SKILL))
		{
			m_eLastSkillResult = SKILL_RESULT::BUSY;
			continue;
		}

		Consume(eSlot);
		Turn_By_Input(Gather_Input());

		m_eChargeKey = eSlot;		/* 누르고 있기 스킬이면 이 키를 떼는 순간 놓는다 */
		if (Use_Skill(strSkillID))
		{
			m_eLastSkillResult = SKILL_RESULT::USED;
			return true;
		}

		m_eLastSkillResult = SKILL_RESULT::REFUSED;
	}

	return false;
}

void CPlayer::Turn_By_Input(const PLAYER_INPUT& tInput)
{
	if (tInput.Is_Held(ACTION::LEFT) && !tInput.Is_Held(ACTION::RIGHT))
		m_fDir = -1.f;
	else if (tInput.Is_Held(ACTION::RIGHT) && !tInput.Is_Held(ACTION::LEFT))
		m_fDir = 1.f;
}

void CPlayer::Move(const PLAYER_INPUT& tInput, f32_t fTimeDelta)
{
	const bool_t isOnGround = Is_OnGround();

	/* 대시: 같은 방향 두 번 */
	const ACTION eDirActions[2] = { ACTION::LEFT, ACTION::RIGHT };
	for (uint32_t i = 0; i < 2; ++i)
	{
		if (!tInput.Is_Pressed(eDirActions[i]))
			continue;

		if (isOnGround && m_fTimeAcc - m_fLastTapTime[i] <= DOUBLE_TAP_TIME)
			m_isDashing = true;

		m_fLastTapTime[i] = m_fTimeAcc;
	}

	f32_t fMoveX = 0.f, fMoveY = 0.f;
	if (tInput.Is_Held(ACTION::LEFT))	fMoveX -= 1.f;
	if (tInput.Is_Held(ACTION::RIGHT))	fMoveX += 1.f;
	if (tInput.Is_Held(ACTION::UP))		fMoveY -= 1.f;
	if (tInput.Is_Held(ACTION::DOWN))	fMoveY += 1.f;

	/* 좌우 입력이 없거나 반대로 돌면 대시 끝 (공중에서는 대시 속도 유지) */
	if (isOnGround && (0.f == fMoveX || fMoveX != m_fDir))
		m_isDashing = false;

	/* 방향 전환은 땅에서만 */
	if (isOnGround && 0.f != fMoveX)
		m_fDir = fMoveX;

	if (isOnGround && tInput.Is_Pressed(ACTION::JUMP))
	{
		m_fVelocityZ = JUMP_POWER;
		m_eState = STATE::JUMP;
		m_pAnimatorCom->Play("jump", true);
		Play_Voice(m_strJumpVoice);
	}

	float3_t vPosition = Get_Position();
	vPosition.x += fMoveX * (m_isDashing ? DASH_SPEED_X : WALK_SPEED_X) * fTimeDelta;
	vPosition.y += fMoveY * SPEED_Y * fTimeDelta;

	vPosition.x = clamp(vPosition.x, g_fFloorLeft, g_fFloorRight);
	vPosition.y = clamp(vPosition.y, g_fFloorTop, g_fFloorBottom);
	Set_Position(vPosition);

	if (isOnGround && STATE::JUMP != m_eState)
	{
		if (0.f == fMoveX && 0.f == fMoveY)
			m_eState = STATE::IDLE;
		else
			m_eState = m_isDashing ? STATE::DASH : STATE::WALK;
	}
}

void CPlayer::Move_By_Action(f32_t fTimeDelta)
{
	if (!m_pAction || 0.f == m_pAction->fMoveSpeed)
		return;

	/* 바라보는 방향 기준. 백스텝은 음수라 뒤로 간다 */
	float3_t vPosition = Get_Position();
	vPosition.x += m_pAction->fMoveSpeed * m_fDir * fTimeDelta;
	vPosition.x = clamp(vPosition.x, g_fFloorLeft, g_fFloorRight);
	Set_Position(vPosition);
}

void CPlayer::Update_Physics(f32_t fTimeDelta)
{
	float3_t vPosition = Get_Position();

	/* 바닥에 붙어 있고 위로 가는 속도도 없으면 할 일 없음 */
	if (vPosition.z <= 0.f && m_fVelocityZ <= 0.f)
		return;

	vPosition.z += m_fVelocityZ * fTimeDelta;
	m_fVelocityZ -= GRAVITY * fTimeDelta;

	/* 착지: 높이(z)만 본다. 바닥은 어디서나 높이 0 */
	if (vPosition.z <= 0.f)
	{
		vPosition.z = 0.f;
		m_fVelocityZ = 0.f;

		if (STATE::JUMP == m_eState)
		{
			m_eState = STATE::IDLE;
			m_isDashing = false;
		}
		/* 공중 동작 중 착지: 프레임과 상관없이 바로 기본 상태 */
		else if (STATE::ACTION == m_eState && m_pAction && m_pAction->isAir)
		{
			End_Action();
			m_isDashing = false;
		}
	}

	Set_Position(vPosition);
}

void CPlayer::Update_Animation()
{
	switch (m_eState)
	{
	case STATE::IDLE:	m_pAnimatorCom->Play("idle");	break;
	case STATE::WALK:	m_pAnimatorCom->Play("walk");	break;
	case STATE::DASH:	m_pAnimatorCom->Play("dash");	break;
	case STATE::JUMP:	break;	/* 점프 시작 시 재생, 마지막 프레임 유지 */
	case STATE::ACTION:	break;	/* Start_Action에서 재생 */
	default:			break;
	}
}
