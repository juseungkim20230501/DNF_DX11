/* CLevel_Field의 개발 도구: ImGui 창(Debug·Animation·QuickSlot·Map), 박스·발밑 표시, 맵 오브젝트 편집.
   USE_IMGUI(Debug 구성에서만 정의)일 때만 컴파일된다 → 배포(Release) 빌드에는 ImGui가 들어가지 않는다 */
#include "Level_Field.h"
#include "Camera_Player.h"

#include "GameInstance.h"
#include "Player.h"
#include "Monster.h"
#include "DeathBurst.h"
#include "BackGround.h"
#include "Level_Loading.h"
#include "DungeonSelect.h"

#include <sstream>

#ifdef USE_IMGUI

#undef new
#include "imgui.h"
#ifdef _DEBUG
#define new DBG_NEW
#endif

/* 피격 반응 중이면 상태와 남은 시간을 주황색으로 쓰고 true */
static bool_t Render_HitReactionText(const CActor& Actor)
{
	const CHitReaction& Reaction = Actor.Get_HitReaction();
	if (!Reaction.Is_Active())
		return false;

	static const char* const pNames[ETOUI(CHitReaction::STATE::END)] = { "NONE", "HIT", "AIR", "DOWN", "GETUP", "DEAD", "HOLD" };
	const ImVec4 vOrange(1.f, 0.6f, 0.2f, 1.f);
	const char* pStop = Actor.Is_HitStopped() ? "  (hitstop)" : "";
	const CHitReaction::STATE eState = Reaction.Get_State();

	if (CHitReaction::STATE::HIT == eState)
		ImGui::TextColored(vOrange, "HIT stun %.2f%s", Reaction.Get_StunTime(), pStop);
	else if (CHitReaction::STATE::AIR == eState)
		ImGui::TextColored(vOrange, "AIR vz %.0f%s", Reaction.Get_VelocityZ(), pStop);
	else
		ImGui::TextColored(vOrange, "%s %.2f%s", pNames[ETOUI(eState)], Reaction.Get_StateTime(), pStop);

	return true;
}

void CLevel_Field::Update_DebugTitle()
{
	/* 자동 테스트가 창 제목으로 레벨·로컬 플레이어 위치를 확인한다 */
	/* 디버그: 레벨 시작 후 가장 길었던 프레임 시간 (멈춤 확인용) */
	static f32_t s_fMaxDelta = 0.f, s_fWindow = 0.f, s_fShown = 0.f;
	s_fMaxDelta = max(s_fMaxDelta, m_fTimeDelta);
	if ((s_fWindow += m_fTimeDelta) >= 1.f)		/* 1초마다 새로 잼 */
	{
		s_fShown = s_fMaxDelta;
		s_fMaxDelta = 0.f;
		s_fWindow = 0.f;
	}
	s_fShown = max(s_fShown, s_fMaxDelta);
	string strTitle = string("DNF - ") + Get_LevelName(m_eLevel) + ":" + to_string(CNetSync::Get().Get_Place().iInstance)
		+ (m_Data.Get_NumRooms() > 1 ? " room" + to_string(m_Data.iRoom + 1) + "/" + to_string(m_Data.Get_NumRooms()) + (m_isRoomCleared ? "open" : "") : string()) + " dtmax" + to_string(static_cast<int32_t>(s_fShown * 1000.f)) + "ms";
	if (m_Actors.iLocalPlayer < m_Actors.Players.size())
	{
		const float3_t vPos = m_Actors.Players[m_Actors.iLocalPlayer]->Get_Position();
		strTitle += " (" + to_string(static_cast<int32_t>(vPos.x)) + ", " + to_string(static_cast<int32_t>(vPos.y)) + ")";
		strTitle += " cam " + to_string(static_cast<int32_t>(m_pCamera->Get_Camera().Get_SnappedPos().x));
	}
	if (CNetSync::Get().Is_Online())
		strTitle += " net #" + to_string(CNetSync::Get().Get_MyID()) + " +" + to_string(CNetSync::Get().Get_Members().size());
	if (CNetSync::Get().Is_InParty())
		strTitle += " party" + to_string(CNetSync::Get().Get_PartyID()) + " lead#" + to_string(CNetSync::Get().Get_PartyLeaderID()) + " n" + to_string(CNetSync::Get().Get_PartyMembers().size());
	if (m_Actors.iLocalPlayer < m_Actors.Players.size())
		strTitle += " me:" + m_Actors.Players[m_Actors.iLocalPlayer]->Get_Animator()->Get_ClipName() + "#" + to_string(m_Actors.Players[m_Actors.iLocalPlayer]->Get_Animator()->Get_Frame())
			+ (m_Actors.Players[m_Actors.iLocalPlayer]->Is_HitStopped() ? " STOP" : "");
	strTitle += m_Network.Is_MonsterHost() ? " HOST" : " PUPPET";
	for (auto& pActor : m_Actors.Monsters)		/* 몬스터 (자동 테스트가 두 창을 비교) */
	{
		auto pMonster = static_pointer_cast<CMonster>(pActor);
		strTitle += " m" + to_string(pMonster->Get_NetID()) + "(" + to_string(static_cast<int32_t>(pMonster->Get_Position().x)) + " hp" + to_string(pMonster->Get_HP())
			+ " " + pMonster->Get_Animator()->Get_ClipName() + (pMonster->Is_Frozen() ? " ICE" : "") + (pMonster->Is_Predicting() ? " PRED" : "") + " z" + to_string(static_cast<int32_t>(pMonster->Get_Position().z)) + ")";
	}
	for (auto& pPlayer : m_Actors.Players)		/* 원격 캐릭터 위치 (자동 테스트가 상대 창의 내 위치와 비교) */
	{
		if (pPlayer->Is_Local())
			continue;
		const float3_t vPos = pPlayer->Get_Position();
		strTitle += " | #" + to_string(pPlayer->Get_PlayerID()) + " (" + to_string(static_cast<int32_t>(vPos.x)) + ", " + to_string(static_cast<int32_t>(vPos.y)) + ") " + pPlayer->Get_Animator()->Get_ClipName()
			+ " [" + pPlayer->Get_ActionName() + "] fx" + to_string(pPlayer->Get_NumEffects()) + " buff" + to_string(pPlayer->Get_Buffs().size());
	}
	SetWindowTextA(g_hWnd, strTitle.c_str());
}

void CLevel_Field::Render_Panel_Debug()
{
	ImGui::SetNextWindowPos(ImVec2(10.f, 10.f), ImGuiCond_FirstUseEver);
	ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	ImGui::Text("FPS : %.1f", ImGui::GetIO().Framerate);
	ImGui::Text("TimeDelta : %.4f", m_fTimeDelta);

	ImGui::SeparatorText("Sprite Batch");
	ImGui::Text("Sprites : %u", CGameInstance::Get().Get_NumSprites());
	ImGui::Text("Draw Calls : %u", CGameInstance::Get().Get_NumSpriteDrawCalls());

	/* 방 규칙: 마을이면 스킬 금지 */
	ImGui::SeparatorText("Room");
	if (ImGui::Checkbox("Skill Enabled (Dungeon)", &m_isSkillEnabled))
	{
		for (auto& pPlayer : m_Actors.Players)
			pPlayer->Set_SkillEnabled(m_isSkillEnabled);
	}

	/* 박스: 표시 켜기 + 크기 조정 (선택한 플레이어 / 몬스터 전체) */
	ImGui::SeparatorText("Boxes");
	ImGui::Checkbox("Show Boxes", &m_isShowBoxes);
	if (m_isShowBoxes)
	{
		if (shared_ptr<CPlayer> pSelected = Get_SelectedPlayer())
		{
			CActor::HURTBOX_DESC& tDesc = pSelected->Get_HurtBoxDesc();
			ImGui::DragFloat4("Player W/D/H/OffX", &tDesc.fWidth, 0.5f, -200.f, 300.f, "%.0f");
		}
		if (!m_Actors.Monsters.empty())
		{
			CActor::HURTBOX_DESC tDesc = m_Actors.Monsters.front()->Get_HurtBoxDesc();
			if (ImGui::DragFloat4("Monster W/D/H/OffX", &tDesc.fWidth, 0.5f, -200.f, 300.f, "%.0f"))
			{
				for (auto& pMonster : m_Actors.Monsters)
					pMonster->Get_HurtBoxDesc() = tDesc;
			}
		}
	}

	bool_t isAI = CMonster::Is_AIEnabled();
	if (ImGui::Checkbox("Monster AI", &isAI))
		CMonster::Set_AIEnabled(isAI);
	ImGui::SameLine();
	if (ImGui::SmallButton("Spawn Monsters"))		/* 테스트용: 처음 배치를 한 번 더 */
		Ready_Layer_Monster(TEXT("Layer_Monster"));
	if (m_Data.Get_NumRooms() > 1)
	{
		ImGui::SameLine();
		ImGui::Text("Room %u/%u%s", m_Data.iRoom + 1, m_Data.Get_NumRooms(), m_isRoomCleared ? " (gate open)" : "");
		/* 테스트용: 게이트 조건 없이 다음 방 (방장이면 다른 사람도 같이) */
		if (!m_Data.Is_LastRoom() && m_Network.Is_MonsterHost())
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Next Room"))
			{
				CNetSync::Get().Send_RoomMove(static_cast<uint8_t>(m_Data.iRoom + 1));
				Start_RoomMove(m_Data.iRoom + 1);
			}
		}
	}
	ImGui::Text("Hits : %u", m_Combat.Get_HitCount());
	for (size_t i = 0; i < m_Actors.Monsters.size(); ++i)
	{
		auto pMonster = static_pointer_cast<CMonster>(m_Actors.Monsters[i]);
		const float3_t vMonsterPos = pMonster->Get_Position();
		ImGui::Text("Monster %zu %s : HP %d/%d  x %.0f  z %.0f ", i, pMonster->Get_Name().c_str(), pMonster->Get_HP(), pMonster->Get_MaxHP(), vMonsterPos.x, vMonsterPos.z);
		ImGui::SameLine();
		if (!Render_HitReactionText(*pMonster))
		{
			static const char* const pMonsterStates[ETOUI(CMonster::STATE::END)] = { "IDLE", "WALK", "WANDER", "ATTACK" };
			const CMonster::STATE eState = pMonster->Get_State();
			ImGui::TextUnformatted(pMonsterStates[ETOUI(eState)]);
			ImGui::SameLine();
			if (CMonster::STATE::ATTACK == eState)
				ImGui::TextColored(ImVec4(1.f, 0.6f, 0.2f, 1.f), "%s%s", pMonster->Get_ActionName().c_str(), pMonster->Is_HitStopped() ? "  (hitstop)" : "");
			else
				ImGui::TextDisabled("cd %.1f", pMonster->Get_Cooldown());
		}
	}
	for (auto& strLog : m_Combat.Get_HitLog())
		ImGui::TextDisabled("%s", strLog.c_str());

	ImGui::SeparatorText("Players");
	for (uint32_t i = 0; i < m_Actors.Players.size(); ++i)
	{
		static const char* pStateNames[] = { "IDLE", "WALK", "DASH", "JUMP", "ACTION" };
		const shared_ptr<CPlayer>& pPlayer = m_Actors.Players[i];
		const float3_t vPosition = pPlayer->Get_Position();

		char szLabel[64] = {};
		sprintf_s(szLabel, "[%u] %s %s", pPlayer->Get_PlayerID(), pPlayer->Get_JobName(), pPlayer->Is_Local() ? "(local)" : "(remote)");
		if (ImGui::Selectable(szLabel, i == m_iSelectedPlayer))
			m_iSelectedPlayer = i;

		ImGui::Text("  HP %d/%d  Pos : x %.0f  y %.0f  z %.0f   State :", pPlayer->Get_HP(), pPlayer->Get_MaxHP(), vPosition.x, vPosition.y, vPosition.z);
		ImGui::SameLine();
		if (!Render_HitReactionText(*pPlayer))
			ImGui::TextUnformatted(pStateNames[ETOUI(pPlayer->Get_State())]);
		if (pPlayer->Get_HP() < pPlayer->Get_MaxHP())
		{
			ImGui::SameLine();
			ImGui::PushID(static_cast<int32_t>(i));
			if (ImGui::SmallButton("Revive"))
				pPlayer->Revive();
			ImGui::PopID();
		}

		/* 슈퍼아머 강제 (외곽선 확인용. 스킬 슈퍼아머가 생기면 동작 데이터가 켜고 끈다) */
		ImGui::SameLine();
		ImGui::PushID(static_cast<int32_t>(i) + 1000);
		bool_t isSuperArmor = pPlayer->Is_AlwaysSuperArmor();
		if (ImGui::Checkbox("SA", &isSuperArmor))
			pPlayer->Set_SuperArmor(isSuperArmor);
		ImGui::PopID();
	}

	/* 선택한 플레이어의 동작·캔슬 창 (Animation 창 Pause + 한 프레임씩과 같이 보면 캔슬 시점을 프레임 단위로 확인할 수 있다) */
	if (shared_ptr<CPlayer> pPlayer = Get_SelectedPlayer())
	{
		shared_ptr<CAnimator> pAnimator = pPlayer->Get_Animator();

		ImGui::SeparatorText("Action");
		if (CPlayer::STATE::ACTION == pPlayer->Get_State())
			ImGui::Text("%s  frame %u / %u", pPlayer->Get_ActionName().c_str(), pAnimator->Get_LocalFrame(), pAnimator->Get_ClipLength());
		else
			ImGui::TextUnformatted("-");

		/* 지금 끊고 들어갈 수 있는 종류: 초록 = 가능 */
		static const char* pCancelNames[ETOUI(CANCEL::END)] = { "combo", "skill", "backstep" };
		ImGui::TextUnformatted("Cancel :");
		for (uint32_t i = 0; i < ETOUI(CANCEL::END); ++i)
		{
			ImGui::SameLine();
			const bool_t isOpen = pPlayer->Can_Cancel(static_cast<CANCEL>(i));
			ImGui::TextColored(isOpen ? ImVec4(0.3f, 1.f, 0.3f, 1.f) : ImVec4(0.5f, 0.5f, 0.5f, 1.f), "%s", pCancelNames[i]);
		}

		/* 선입력 버퍼에 남아 있는 입력 */
		static const pair<ACTION, const char*> BufferNames[] = { { ACTION::ATTACK, "X" }, { ACTION::BACKSTEP, "Z" },
			{ ACTION::SLOT_0, "A" }, { ACTION::SLOT_1, "S" }, { ACTION::SLOT_2, "D" }, { ACTION::SLOT_3, "F" }, { ACTION::SLOT_4, "G" }, { ACTION::SLOT_5, "H" } };
		ImGui::TextUnformatted("Buffer :");
		for (auto& Pair : BufferNames)
		{
			if (!pPlayer->Is_Buffered(Pair.first))
				continue;
			ImGui::SameLine();
			ImGui::TextUnformatted(Pair.second);
		}
	}

	ImGui::End();
}

void CLevel_Field::Render_Panel_Animation()
{
	shared_ptr<CPlayer> pPlayer = Get_SelectedPlayer();
	if (!pPlayer)
		return;

	shared_ptr<CAnimator> pAnimator = pPlayer->Get_Animator();

	ImGui::SetNextWindowPos(ImVec2(static_cast<f32_t>(g_iWinSizeX) - 10.f, 10.f), ImGuiCond_FirstUseEver, ImVec2(1.f, 0.f));
	ImGui::Begin("Animation", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	/* 미리보기: 켜 두면 상태 전환·이동 없이 고른 클립만 재생 (클립을 고르면 자동으로 켜짐) */
	bool_t isPreview = pPlayer->Is_Preview();
	if (ImGui::Checkbox("Preview", &isPreview))
		pPlayer->Set_Preview(isPreview);
	ImGui::SameLine();
	bool_t isRepeat = pPlayer->Is_PreviewRepeat();
	if (ImGui::Checkbox("Repeat", &isRepeat))
		pPlayer->Set_PreviewRepeat(isRepeat);
	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("Preview: stop state/move/input, play only this clip\nRepeat: replay in preview only (anim.json loop unchanged)");

	/* 모션 선택 */
	if (ImGui::BeginCombo("Clip", pAnimator->Get_ClipName().c_str()))
	{
		for (auto& Pair : pAnimator->Get_Clips())
		{
			if (ImGui::Selectable(Pair.first.c_str(), Pair.first == pAnimator->Get_ClipName()))
			{
				pPlayer->Set_Preview(true);
				pAnimator->Play(Pair.first, true);
			}
		}
		ImGui::EndCombo();
	}

	/* 구간·속도 수정 (anim.json 값 맞추기용) */
	CAnimator::ANIM_CLIP* pClip = pAnimator->Find_Clip(pAnimator->Get_ClipName());
	if (pClip)
	{
		int32_t iRange[2] = { static_cast<int32_t>(pClip->iStart), static_cast<int32_t>(pClip->iEnd) };
		if (ImGui::DragInt2("Start / End", iRange, 0.2f, 0, static_cast<int32_t>(pPlayer->Get_NumFrames()) - 1))
		{
			pClip->iStart = static_cast<uint32_t>(iRange[0]);
			pClip->iEnd = static_cast<uint32_t>(max(iRange[0], iRange[1]));
			pAnimator->Play(pAnimator->Get_ClipName(), true);
		}
		ImGui::DragFloat("Fps", &pClip->fFps, 0.1f, 1.f, 60.f);
		if (ImGui::Checkbox("Loop", &pClip->isLoop))
			pAnimator->Play(pAnimator->Get_ClipName(), true);
	}

	/* 일시정지 + 한 프레임씩 */
	bool_t isPaused = pAnimator->Is_Paused();
	if (ImGui::Checkbox("Pause", &isPaused))
		pAnimator->Set_Paused(isPaused);
	ImGui::SameLine();
	if (ImGui::ArrowButton("##Prev", ImGuiDir_Left))
		pAnimator->Step(-1);
	ImGui::SameLine();
	if (ImGui::ArrowButton("##Next", ImGuiDir_Right))
		pAnimator->Step(1);
	ImGui::SameLine();
	ImGui::Text("Frame %u", pAnimator->Get_Frame());

	/* 좌우 반전, 발밑 기준점 */
	bool_t isLeft = pPlayer->Get_Dir() < 0.f;
	if (ImGui::Checkbox("Face Left", &isLeft))
		pPlayer->Set_Dir(isLeft ? -1.f : 1.f);

	float2_t vPivot = pAnimator->Get_Pivot();
	if (ImGui::DragFloat2("Pivot", &vPivot.x, 1.f, 0.f, 500.f, "%.0f"))
		pAnimator->Set_Pivot(vPivot);

	if (ImGui::Button("Save anim.json"))
		m_isAnimSaved = SUCCEEDED(pAnimator->Save());
	if (m_isAnimSaved)
	{
		ImGui::SameLine();
		ImGui::TextUnformatted("Saved");
	}

	Render_ActionCancel(pPlayer);

	ImGui::End();

	/* 발밑 위치 십자 표시 (월드 → 화면) */
	const float2_t vFootWorld = pPlayer->Get_FootScreenPos();
	const float2_t vFoot = m_pCamera->Get_Camera().To_Screen(vFootWorld.x, vFootWorld.y);
	ImDrawList* pDrawList = ImGui::GetBackgroundDrawList();
	pDrawList->AddLine(ImVec2(vFoot.x - 10.f, vFoot.y), ImVec2(vFoot.x + 10.f, vFoot.y), IM_COL32(255, 60, 60, 255));
	pDrawList->AddLine(ImVec2(vFoot.x, vFoot.y - 10.f), ImVec2(vFoot.x, vFoot.y + 10.f), IM_COL32(255, 60, 60, 255));
}

/* 2.5D 박스를 화면에 그린다. 화면 좌표 = (x, y - z).
   앞면(y 큰 쪽)과 뒷면(y 작은 쪽) 사각형을 모서리끼리 이어 기울어진 상자로 보이게 하고,
   바닥(z = 0)에 깊이 띠를 깔아서 공중에 있어도 "어느 줄에 있는지"가 보이게 한다 */
static void Draw_Box3(ImDrawList* pDrawList, const BOX3& Box, ImU32 iColor, const CAMERA2D& Camera)
{
	/* 월드 → 화면: 카메라 위치를 빼고 배율을 곱한다 (높이 z도 같은 배율) */
	const float2_t vMin = Camera.To_Screen(Box.vMin.x, Box.vMin.y), vMax = Camera.To_Screen(Box.vMax.x, Box.vMax.y);
	const f32_t x0 = vMin.x, x1 = vMax.x;
	const f32_t yBack = vMin.y, yFront = vMax.y;
	const f32_t z0 = Box.vMin.z * Camera.Get_ScaleY(), z1 = Box.vMax.z * Camera.Get_ScaleY();

	/* 바닥 깊이 띠 (반투명) */
	const ImU32 iFloorColor = (iColor & 0x00FFFFFF) | (60u << IM_COL32_A_SHIFT);
	pDrawList->AddRectFilled(ImVec2(x0, yBack), ImVec2(x1, yFront), iFloorColor);

	/* 뒷면 → 앞면 순서로 그려야 앞면 선이 위에 보인다 */
	const ImVec2 vBack[4] = { { x0, yBack - z1 }, { x1, yBack - z1 }, { x1, yBack - z0 }, { x0, yBack - z0 } };
	const ImVec2 vFront[4] = { { x0, yFront - z1 }, { x1, yFront - z1 }, { x1, yFront - z0 }, { x0, yFront - z0 } };

	pDrawList->AddPolyline(vBack, 4, iColor, ImDrawFlags_Closed, 1.f);
	for (uint32_t i = 0; i < 4; ++i)
		pDrawList->AddLine(vBack[i], vFront[i], iColor, 1.f);
	pDrawList->AddPolyline(vFront, 4, iColor, ImDrawFlags_Closed, 2.f);
}

/* 타원 기둥 (바닥 모양이 타원인 공격 범위): 바닥 타원 + 윗면 타원 + 좌우 끝 세로선. 바닥은 반투명으로 채운다 */
static void Draw_Ellipse3(ImDrawList* pDrawList, const ELLIPSE3& Ellipse, ImU32 iColor, const CAMERA2D& Camera)
{
	constexpr uint32_t SEGMENTS = 40;
	const f32_t z0 = Ellipse.fMinZ * Camera.Get_ScaleY(), z1 = Ellipse.fMaxZ * Camera.Get_ScaleY();

	ImVec2 vBottom[SEGMENTS], vTop[SEGMENTS];
	for (uint32_t i = 0; i < SEGMENTS; ++i)
	{
		const f32_t fAngle = XM_2PI * i / SEGMENTS;
		const float2_t vPoint = Camera.To_Screen(Ellipse.vCenter.x + Ellipse.vRadius.x * cosf(fAngle), Ellipse.vCenter.y + Ellipse.vRadius.y * sinf(fAngle));
		vBottom[i] = ImVec2(vPoint.x, vPoint.y - z0);
		vTop[i] = ImVec2(vPoint.x, vPoint.y - z1);
	}

	const ImU32 iFloorColor = (iColor & 0x00FFFFFF) | (60u << IM_COL32_A_SHIFT);
	pDrawList->AddConvexPolyFilled(vBottom, SEGMENTS, iFloorColor);
	pDrawList->AddPolyline(vTop, SEGMENTS, iColor, ImDrawFlags_Closed, 1.f);
	pDrawList->AddLine(vBottom[0], vTop[0], iColor, 1.f);
	pDrawList->AddLine(vBottom[SEGMENTS / 2], vTop[SEGMENTS / 2], iColor, 1.f);
	pDrawList->AddPolyline(vBottom, SEGMENTS, iColor, ImDrawFlags_Closed, 2.f);
}

/* hit 모양대로 그린다 */
static void Draw_HitShape(ImDrawList* pDrawList, const BOX3& Box, const HIT_DESC& Hit, ImU32 iColor, const CAMERA2D& Camera)
{
	if (HIT_SHAPE::ELLIPSE == Hit.eShape)
		Draw_Ellipse3(pDrawList, ELLIPSE3::Inscribed(Box), iColor, Camera);
	else
		Draw_Box3(pDrawList, Box, iColor, Camera);
}

void CLevel_Field::Render_Boxes()
{
	if (!m_isShowBoxes)
		return;

	ImDrawList* pDrawList = ImGui::GetBackgroundDrawList();
	const CAMERA2D& Camera = m_pCamera->Get_Camera();

	/* 맞은 액터: 피격 박스를 잠깐 빨갛게 채운다 (판정 확인용) */
	for (auto& [pActor, fFlash] : m_Combat.Get_HitFlash())
	{
		const BOX3 Box = pActor->Get_HurtBox();
		const uint32_t iAlpha = static_cast<uint32_t>(160.f * fFlash / 0.2f);
		const float2_t vTop = Camera.To_Screen(Box.vMin.x, Box.vMax.y - Box.vMax.z), vBottom = Camera.To_Screen(Box.vMax.x, Box.vMax.y - Box.vMin.z);
		pDrawList->AddRectFilled(ImVec2(vTop.x, vTop.y), ImVec2(vBottom.x, vBottom.y), IM_COL32(255, 40, 40, iAlpha));
	}

	/* 피격 박스: 플레이어 하늘색, 몬스터 노란색 */
	for (auto& pPlayer : m_Actors.Players)
		Draw_Box3(pDrawList, pPlayer->Get_HurtBox(), IM_COL32(80, 200, 255, 255), Camera);
	for (auto& pMonster : m_Actors.Monsters)
		Draw_Box3(pDrawList, pMonster->Get_HurtBox(), IM_COL32(255, 220, 60, 255), Camera);

	/* 공격 박스: 켜진 hit은 빨간색. 미리보기 중에는 꺼진 hit도 흐리게 그려서 위치를 미리 맞출 수 있게 한다 */
	auto Draw_HitBoxes = [&](const CActor& Actor, bool_t isPreview) {
		const ACTION_DESC* pAction = Actor.Get_ShownAction();
		if (!pAction)
			return;

		for (auto& Hit : pAction->Hits)
		{
			if (Actor.Is_HitActive(Hit))
				Draw_HitShape(pDrawList, Actor.Make_HitBox(Hit), Hit, IM_COL32(255, 60, 60, 255), Camera);
			else if (isPreview)
				Draw_HitShape(pDrawList, Actor.Make_HitBox(Hit), Hit, IM_COL32(255, 60, 60, 90), Camera);
		}

		/* 투사체: 켜진 hit은 주황색 */
		for (auto& Instance : Actor.Get_EffectPlayer().Get_Instances())
		{
			if (!Instance.Is_Projectile())
				continue;
			const int32_t iStep = static_cast<int32_t>(Instance.Get_Step());
			for (auto& Hit : Instance.pProjectile->Hits)
			{
				if (iStep >= Hit.iFrameFrom && iStep <= Hit.iFrameTo)
					Draw_HitShape(pDrawList, CActor::Make_HitBox(Hit, Instance.vPosition, Instance.fDir), Hit, IM_COL32(255, 150, 40, 255), Camera);
			}
		}
	};
	for (auto& pPlayer : m_Actors.Players)
		Draw_HitBoxes(*pPlayer, pPlayer->Is_Preview());
	for (auto& pMonster : m_Actors.Monsters)
		Draw_HitBoxes(*pMonster, false);
}

void CLevel_Field::Render_ActionCancel(const shared_ptr<CPlayer>& pPlayer)
{
	/* 지금 클립을 쓰는 동작의 캔슬 시점을 프레임 타임라인으로 보여 주고 클릭으로 고친다.
	   고친 값은 실행 중인 동작에도 바로 적용된다 (같은 데이터를 가리키므로) */
	shared_ptr<CAnimator> pAnimator = pPlayer->Get_Animator();
	const CAnimator::ANIM_CLIP* pClip = pAnimator->Find_Clip(pAnimator->Get_ClipName());
	if (!pClip)
		return;

	const int32_t iLength = static_cast<int32_t>(pClip->iEnd) - static_cast<int32_t>(pClip->iStart) + 1;
	const int32_t iCurrent = static_cast<int32_t>(pAnimator->Get_LocalFrame());

	static const ImU32 CancelColors[ETOUI(CANCEL::END)] = { IM_COL32(80, 150, 255, 255), IM_COL32(80, 220, 100, 255), IM_COL32(255, 160, 60, 255) };
	const f32_t fCellW = 22.f, fCellH = 16.f, fGap = 2.f, fLabelW = 70.f;

	ImGui::SeparatorText("Cancel / Hit / FX (actions.json)");

	bool_t isAny = false;
	for (auto& [strName, Desc] : pPlayer->Get_ActionTable().Get_Actions())
	{
		if (Desc.strClip != pAnimator->Get_ClipName())
			continue;

		isAny = true;
		ImGui::PushID(strName.c_str());

		if (Desc.strNext.empty())
			ImGui::TextUnformatted(strName.c_str());
		else
			ImGui::Text("%s  -> %s", strName.c_str(), Desc.strNext.c_str());

		ImDrawList* pDrawList = ImGui::GetWindowDrawList();

		/* 프레임 번호 줄 (지금 재생 중인 프레임은 노란 테두리) */
		ImGui::TextUnformatted("frame");
		for (int32_t i = 0; i < iLength; ++i)
		{
			ImGui::SameLine(0 == i ? fLabelW : 0.f, 0 == i ? -1.f : fGap);
			ImGui::Dummy(ImVec2(fCellW, fCellH));
			const ImVec2 vMin = ImGui::GetItemRectMin(), vMax = ImGui::GetItemRectMax();
			char szNum[8] = {};
			sprintf_s(szNum, "%d", i);
			pDrawList->AddText(ImVec2(vMin.x + 6.f, vMin.y), IM_COL32(200, 200, 200, 255), szNum);
			if (i == iCurrent)
				pDrawList->AddRect(vMin, vMax, IM_COL32(255, 230, 0, 255), 0.f, 0, 2.f);
		}

		/* 캔슬 종류별 줄: 색칠된 칸 = 그 종류로 끊을 수 있는 프레임. 왼쪽 클릭 = 여기부터 가능, 오른쪽 클릭 = 불가 */
		for (uint32_t c = 0; c < ETOUI(CANCEL::END); ++c)
		{
			int32_t& iFrom = Desc.iCancelFrom[c];

			ImGui::PushID(static_cast<int32_t>(c));
			ImGui::TextUnformatted(CANCEL_NAMES[c]);
			for (int32_t i = 0; i < iLength; ++i)
			{
				ImGui::SameLine(0 == i ? fLabelW : 0.f, 0 == i ? -1.f : fGap);
				ImGui::PushID(i);
				ImGui::InvisibleButton("cell", ImVec2(fCellW, fCellH), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))		{ iFrom = i;	m_isActionSaved = false; }
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right))	{ iFrom = -1;	m_isActionSaved = false; }
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s from frame %d\nleft click: open from here / right click: disable", CANCEL_NAMES[c], i);

				const bool_t isOpen = iFrom >= 0 && i >= iFrom;
				pDrawList->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), isOpen ? CancelColors[c] : IM_COL32(60, 60, 60, 255));
				ImGui::PopID();
			}

			ImGui::SameLine();
			if (iFrom < 0)
				ImGui::TextDisabled("off");
			else if (iFrom >= iLength)
				ImGui::TextColored(ImVec4(1.f, 0.3f, 0.3f, 1.f), "%d (out of clip 0-%d)", iFrom, iLength - 1);
			else
				ImGui::Text("%d", iFrom);
			ImGui::PopID();
		}

		/* 공격 박스 줄: 빨간 칸 = 박스가 켜진 프레임. 왼쪽 클릭 = 시작, 오른쪽 클릭 = 끝 */
		int32_t iRemove = -1;
		for (int32_t h = 0; h < static_cast<int32_t>(Desc.Hits.size()); ++h)
		{
			HIT_DESC& Hit = Desc.Hits[h];

			ImGui::PushID(100 + h);
			ImGui::Text("hit %d", h);
			for (int32_t i = 0; i < iLength; ++i)
			{
				ImGui::SameLine(0 == i ? fLabelW : 0.f, 0 == i ? -1.f : fGap);
				ImGui::PushID(i);
				ImGui::InvisibleButton("cell", ImVec2(fCellW, fCellH), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
				{
					Hit.iFrameFrom = i;
					Hit.iFrameTo = max(Hit.iFrameTo, i);
					m_isActionSaved = false;
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				{
					Hit.iFrameTo = i;
					Hit.iFrameFrom = min(Hit.iFrameFrom, i);
					m_isActionSaved = false;
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("hit %d frame %d\nleft click: start / right click: end", h, i);

				const bool_t isOn = i >= Hit.iFrameFrom && i <= Hit.iFrameTo;
				pDrawList->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), isOn ? IM_COL32(230, 60, 60, 255) : IM_COL32(60, 60, 60, 255));
				ImGui::PopID();
			}

			ImGui::SameLine();
			if (Hit.iFrameTo >= iLength)
				ImGui::TextColored(ImVec4(1.f, 0.3f, 0.3f, 1.f), "%d-%d (out of clip)", Hit.iFrameFrom, Hit.iFrameTo);
			else
				ImGui::Text("%d-%d", Hit.iFrameFrom, Hit.iFrameTo);
			ImGui::SameLine();
			if (ImGui::SmallButton("x"))
				iRemove = h;

			/* 박스 크기: 앞쪽 거리, 높이, 깊이 (발밑 기준, 오른쪽을 볼 때) */
			ImGui::Indent(fLabelW - ImGui::GetStyle().ItemSpacing.x);
			ImGui::SetNextItemWidth(120.f);
			if (ImGui::DragFloat2("front x", Hit.fX, 1.f, -300.f, 400.f, "%.0f"))	m_isActionSaved = false;
			ImGui::SetNextItemWidth(120.f);
			if (ImGui::DragFloat2("z", Hit.fZ, 1.f, -100.f, 400.f, "%.0f"))			m_isActionSaved = false;
			ImGui::SameLine();
			ImGui::SetNextItemWidth(50.f);
			if (ImGui::DragFloat("depth", &Hit.fDepth, 0.5f, 1.f, 200.f, "%.0f"))	m_isActionSaved = false;
			ImGui::SameLine();
			bool_t isEllipse = HIT_SHAPE::ELLIPSE == Hit.eShape;
			if (ImGui::Checkbox("ellipse", &isEllipse))
			{
				Hit.eShape = isEllipse ? HIT_SHAPE::ELLIPSE : HIT_SHAPE::BOX;
				m_isActionSaved = false;
			}
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("ground ellipse that fits the box (front x, depth)");
			ImGui::SetNextItemWidth(60.f);
			if (ImGui::DragFloat("stun", &Hit.fStun, 0.01f, 0.f, 3.f, "%.2f"))		m_isActionSaved = false;
			ImGui::SameLine();
			ImGui::SetNextItemWidth(60.f);
			if (ImGui::DragFloat("hitstop", &Hit.fHitStop, 0.005f, 0.f, 0.5f, "%.3f"))	m_isActionSaved = false;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("seconds. 0.016 = 1 frame at 60fps");
			ImGui::SameLine();
			ImGui::SetNextItemWidth(60.f);
			if (ImGui::DragFloat("push", &Hit.fPush, 5.f, 0.f, 2000.f, "%.0f"))		m_isActionSaved = false;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("knockback start speed px/s\ndistance = push^2 / (2 x %.0f) = %.0f px", CHitReaction::KNOCKBACK_FRICTION,
					Hit.fPush * Hit.fPush / (2.f * CHitReaction::KNOCKBACK_FRICTION));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(60.f);
			if (ImGui::DragFloat("launch", &Hit.fLaunch, 10.f, 0.f, 2000.f, "%.0f"))	m_isActionSaved = false;
			const bool_t isLaunchHovered = ImGui::IsItemHovered();
			ImGui::SameLine();
			ImGui::SetNextItemWidth(60.f);
			if (ImGui::DragInt("damage", &Hit.iDamage, 1.f, 0, 100000))	m_isActionSaved = false;
			if (isLaunchHovered)
				ImGui::SetTooltip("launch start z speed px/s (0 = no launch)\npeak height = launch^2 / (2 x %.0f) = %.0f px\nair time = %.2f s",
					CHitReaction::GRAVITY, Hit.fLaunch * Hit.fLaunch / (2.f * CHitReaction::GRAVITY), 2.f * Hit.fLaunch / CHitReaction::GRAVITY);
			ImGui::Unindent(fLabelW - ImGui::GetStyle().ItemSpacing.x);

			ImGui::PopID();
		}

		if (iRemove >= 0)
		{
			Desc.Hits.erase(Desc.Hits.begin() + iRemove);
			m_isActionSaved = false;
		}

		if (ImGui::SmallButton("+ Hit"))
		{
			HIT_DESC Hit{};
			Hit.iFrameFrom = Hit.iFrameTo = min(iCurrent, iLength - 1);
			Desc.Hits.push_back(Hit);
			m_isActionSaved = false;
		}

		/* 이펙트 줄: 보라 칸 = 시작 프레임, 옅은 칸 = 이펙트가 남아 있는 구간(클립 속도로 환산). 왼쪽 클릭 = 시작 프레임 */
		CEffectTable& EffectTable = pPlayer->Get_EffectTable();
		const f32_t fClipFps = pClip->fFps;
		int32_t iRemoveFx = -1;
		for (int32_t e = 0; e < static_cast<int32_t>(Desc.Effects.size()); ++e)
		{
			EFFECT_REF& Ref = Desc.Effects[e];
			const EFFECT_DESC* pEffect = EffectTable.Find(Ref.strName);
			const int32_t iSpan = pEffect ? max(1, static_cast<int32_t>(ceilf(pEffect->Get_Duration() * fClipFps))) : 1;

			ImGui::PushID(200 + e);
			ImGui::Text("fx %d", e);
			for (int32_t i = 0; i < iLength; ++i)
			{
				ImGui::SameLine(0 == i ? fLabelW : 0.f, 0 == i ? -1.f : fGap);
				ImGui::PushID(i);
				ImGui::InvisibleButton("cell", ImVec2(fCellW, fCellH));
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))	{ Ref.iFrame = i;	m_isActionSaved = false; }
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("fx %d frame %d\nleft click: start here", e, i);

				ImU32 Color = IM_COL32(60, 60, 60, 255);
				if (i == Ref.iFrame)									Color = IM_COL32(190, 90, 255, 255);
				else if (i > Ref.iFrame && i < Ref.iFrame + iSpan)		Color = IM_COL32(110, 70, 150, 255);
				pDrawList->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), Color);
				ImGui::PopID();
			}

			ImGui::SameLine();
			ImGui::SetNextItemWidth(90.f);
			if (ImGui::BeginCombo("##name", Ref.strName.c_str()))
			{
				for (auto& [strFx, FxDesc] : EffectTable.Get_Effects())
				{
					if (ImGui::Selectable(strFx.c_str(), strFx == Ref.strName))
					{
						Ref.strName = strFx;
						m_isActionSaved = false;
					}
				}
				ImGui::EndCombo();
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("x"))
				iRemoveFx = e;

			ImGui::PopID();
		}

		if (iRemoveFx >= 0)
		{
			Desc.Effects.erase(Desc.Effects.begin() + iRemoveFx);
			m_isActionSaved = false;
		}

		ImGui::SameLine();
		if (ImGui::SmallButton("+ FX") && !EffectTable.Get_Effects().empty())
		{
			Desc.Effects.push_back(EFFECT_REF{ EffectTable.Get_Effects().begin()->first, min(iCurrent, iLength - 1) });
			m_isActionSaved = false;
		}

		ImGui::PopID();
	}

	if (!isAny)
	{
		ImGui::TextDisabled("no action uses this clip");
		return;
	}

	if (ImGui::Button("Save actions.json"))
		m_isActionSaved = SUCCEEDED(pPlayer->Get_ActionTable().Save());
	if (m_isActionSaved)
	{
		ImGui::SameLine();
		ImGui::TextUnformatted("Saved");
	}

	/* 이펙트 자체 값: 기준점(원본 캔버스에서 발밑이 오는 점), 재생 속도. 같은 이펙트를 쓰는 모든 동작에 적용 */
	if (ImGui::TreeNode("Effects (effects.json)"))
	{
		for (auto& [strFx, FxDesc] : pPlayer->Get_EffectTable().Get_Effects())
		{
			ImGui::PushID(strFx.c_str());
			ImGui::TextUnformatted(strFx.c_str());
			ImGui::SameLine(70.f);
			ImGui::SetNextItemWidth(110.f);
			ImGui::DragFloat2("pivot", &FxDesc.vPivot.x, 1.f, -1000.f, 2000.f, "%.0f");
			ImGui::SameLine();
			ImGui::SetNextItemWidth(50.f);
			ImGui::DragFloat("fps", &FxDesc.fFps, 0.5f, 1.f, 120.f, "%.0f");
			ImGui::PopID();
		}

		if (ImGui::Button("Save effects.json"))
			pPlayer->Get_EffectTable().Save();

		ImGui::TreePop();
	}
}

void CLevel_Field::Render_Panel_QuickSlot()
{
	shared_ptr<CPlayer> pPlayer = Get_SelectedPlayer();
	if (!pPlayer || !pPlayer->Is_Local())
		return;

	static const char* pSlotKeys[QUICKSLOT_COUNT] = { "A", "S", "D", "F", "G", "H" };
	static const char* pResultNames[] = { "-", "USED", "EMPTY_SLOT", "DISABLED", "BUSY", "COOLDOWN", "REFUSED" };

	CQuickSlot& QuickSlot = pPlayer->Get_QuickSlot();
	const vector<string>& SkillList = pPlayer->Get_SkillList();

	ImGui::SetNextWindowPos(ImVec2(10.f, static_cast<f32_t>(g_iWinSizeY) - 10.f), ImGuiCond_FirstUseEver, ImVec2(0.f, 1.f));
	ImGui::Begin("QuickSlot", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

	/* 슬롯마다 스킬 고르기. 이미 다른 슬롯에 있던 스킬은 그쪽에서 빠진다 */
	for (uint32_t i = 0; i < QUICKSLOT_COUNT; ++i)
	{
		ImGui::PushID(static_cast<int32_t>(i));
		ImGui::SetNextItemWidth(180.f);

		const string& strCurrent = QuickSlot.Get_Skill(i);
		if (ImGui::BeginCombo(pSlotKeys[i], strCurrent.empty() ? "(empty)" : strCurrent.c_str()))
		{
			if (ImGui::Selectable("(empty)", strCurrent.empty()))
				QuickSlot.Set_Skill(i, string());

			for (auto& strSkill : SkillList)
			{
				if (ImGui::Selectable(strSkill.c_str(), strSkill == strCurrent))
					QuickSlot.Set_Skill(i, strSkill);
			}
			ImGui::EndCombo();
		}

		/* 쿨타임 */
		const f32_t fCooldown = strCurrent.empty() ? 0.f : pPlayer->Get_Cooldown(strCurrent);
		if (fCooldown > 0.f)
		{
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.f, 0.5f, 0.3f, 1.f), "%.1fs", fCooldown);
		}

		ImGui::PopID();
	}

	if (ImGui::Button("Save quickslot.json"))
		m_isQuickSlotSaved = SUCCEEDED(pPlayer->Save_QuickSlot());
	if (m_isQuickSlotSaved)
	{
		ImGui::SameLine();
		ImGui::TextUnformatted("Saved");
	}

	ImGui::Text("Last : %s -> %s", pPlayer->Get_LastSkillRequest().c_str(), pResultNames[ETOUI(pPlayer->Get_LastSkillResult())]);

	ImGui::End();
}

void CLevel_Field::Render_Panel_Map()
{
	ImGui::SetNextWindowPos(ImVec2(10.f, 360.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Map"))
	{
		ImGui::End();
		return;
	}

	ImGui::Text("%s  camera x %.0f", Get_LevelName(m_eLevel), m_pCamera->Get_Camera().vPos.x);

	/* 데드존: 화면 비율. 플레이어가 이 범위를 벗어나면 카메라가 따라간다 */
	if (ImGui::DragFloat("Zoom", &m_pCamera->Get_Camera().fZoom, 0.002f, 0.5f, 3.f, "%.3f"))
		m_pCamera->Get_Camera().Clamp();
	ImGui::SameLine();
	if (ImGui::SmallButton("Default"))
	{
		m_pCamera->Get_Camera().fZoom = g_fDefaultZoom;
		m_pCamera->Get_Camera().Clamp();
	}
	ImGui::DragFloatRange2("Dead Zone", &m_pCamera->Get_Camera().fDeadLeft, &m_pCamera->Get_Camera().fDeadRight, 0.005f, 0.f, 1.f, "%.2f");

	if (!m_pBackGround)
	{
		ImGui::End();
		return;
	}

	if (ImGui::DragFloat("Map Width", &m_pBackGround->Get_MapWidth(), 1.f, 100.f, 10000.f, "%.0f"))
		m_pCamera->Get_Camera().fMapRight = m_pBackGround->Get_MapWidth();

	/* 레이어: 위치·반복 간격·시차를 화면을 보며 맞춘다 */
	auto& Layers = m_pBackGround->Get_Layers();
	for (uint32_t i = 0; i < Layers.size(); ++i)
	{
		MAP_LAYER& Layer = Layers[i];
		ImGui::PushID(static_cast<int32_t>(i));
		if (ImGui::TreeNode("layer", "%u  %s", i, Layer.strSheet.c_str()))
		{
			ImGui::DragFloat2("Pos", &Layer.fX, 1.f, -5000.f, 5000.f, "%.0f");
			ImGui::DragFloat("Step", &Layer.fStep, 1.f, 0.f, 5000.f, "%.0f");
			int32_t iCount = static_cast<int32_t>(Layer.iCount);
			if (ImGui::DragInt("Count (0 = fill)", &iCount, 0.1f, 0, 100))
				Layer.iCount = static_cast<uint32_t>(max(iCount, 0));
			ImGui::DragFloat("Parallax", &Layer.fParallax, 0.005f, 0.f, 1.5f, "%.3f");
			ImGui::Checkbox("Additive", &Layer.isAdditive);

			/* 프레임 순서: "0 1 2" 처럼 공백으로 */
			char szFrames[128] = {};
			string strFrames;
			for (uint32_t iFrame : Layer.Frames)
				strFrames += to_string(iFrame) + " ";
			strcpy_s(szFrames, strFrames.c_str());
			if (ImGui::InputText("Frames", szFrames, sizeof(szFrames), ImGuiInputTextFlags_EnterReturnsTrue))
			{
				vector<uint32_t> Frames;
				istringstream Stream(szFrames);
				for (uint32_t iFrame = 0; Stream >> iFrame;)
					Frames.push_back(iFrame);
				if (!Frames.empty())
					Layer.Frames = Frames;
			}
			ImGui::TreePop();
		}
		ImGui::PopID();
	}

	Render_MapObjectEditor();

	if (ImGui::Button("Save Map"))
	{
		FIELD_DATA Data = m_Data;
		Data.Layers = Layers;
		Data.Objects = m_pBackGround->Get_Objects();
		Data.fWidth = m_pBackGround->Get_MapWidth();
		m_isMapSaved = SUCCEEDED(Save_FieldMap(m_eLevel, Data));
		/* 방이 있으면 지금 방 데이터도 고친 값으로 (다른 방에 갔다 와도 유지) */
		if (m_isMapSaved && m_Data.iRoom < m_Data.Rooms.size())
		{
			FIELD_ROOM& Room = m_Data.Rooms[m_Data.iRoom];
			Room.Layers = Data.Layers;
			Room.Objects = Data.Objects;
			Room.fWidth = Data.fWidth;
		}
	}
	if (m_isMapSaved)
	{
		ImGui::SameLine();
		ImGui::TextUnformatted("Saved");
	}

	ImGui::End();

	Update_ObjectDrag();
	Render_MapEditOverlay();
}

void CLevel_Field::Render_MapObjectEditor()
{
	vector<MAP_OBJECT>& Objects = m_pBackGround->Get_Objects();
	if (m_iSelectedObject >= static_cast<int32_t>(Objects.size()))
		m_iSelectedObject = -1;

	ImGui::SeparatorText("Objects");
	if (ImGui::Checkbox("Edit Objects (click / drag)", &m_isEditObjects) && !m_isEditObjects)
		m_isDraggingObject = false;

	/* 추가: 팔레트(맵 폴더의 시트)에서 골라 화면 가운데에 놓는다 */
	if (!m_Data.Palette.empty())
	{
		m_iPaletteIndex = clamp(m_iPaletteIndex, 0, static_cast<int32_t>(m_Data.Palette.size()) - 1);
		ImGui::SetNextItemWidth(200.f);
		if (ImGui::BeginCombo("##Palette", m_Data.Palette[m_iPaletteIndex].c_str()))
		{
			for (int32_t i = 0; i < static_cast<int32_t>(m_Data.Palette.size()); ++i)
			{
				if (ImGui::Selectable(m_Data.Palette[i].c_str(), i == m_iPaletteIndex))
					m_iPaletteIndex = i;
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ImGui::Button("+ Object"))
		{
			MAP_OBJECT Object{};
			Object.strSheet = m_Data.Palette[m_iPaletteIndex];
			Object.fX = roundf(m_pCamera->Get_Camera().vPos.x + m_pCamera->Get_Camera().Get_ViewWidth() * 0.5f - 100.f);
			Object.fY = 100.f;
			Objects.push_back(Object);
			m_iSelectedObject = static_cast<int32_t>(Objects.size()) - 1;
		}
	}

	/* 목록 */
	if (ImGui::BeginListBox("##ObjectList", ImVec2(-FLT_MIN, 6.f * ImGui::GetTextLineHeightWithSpacing())))
	{
		static const char* const pLayerNames[] = { "back", "sort", "front" };
		for (int32_t i = 0; i < static_cast<int32_t>(Objects.size()); ++i)
		{
			char szLabel[128] = {};
			sprintf_s(szLabel, "%2d  %s  (%.0f, %.0f)  %s##obj%d", i, Objects[i].strSheet.c_str(), Objects[i].fX, Objects[i].fY,
				pLayerNames[ETOUI(Objects[i].eLayer)], i);
			if (ImGui::Selectable(szLabel, i == m_iSelectedObject))
				m_iSelectedObject = i;
		}
		ImGui::EndListBox();
	}

	if (m_iSelectedObject < 0)
		return;

	/* 고른 오브젝트 속성 */
	MAP_OBJECT& Object = Objects[m_iSelectedObject];
	ImGui::PushID("selected");

	if (ImGui::BeginCombo("Sheet", Object.strSheet.c_str()))
	{
		for (auto& strSheet : m_Data.Palette)
		{
			if (ImGui::Selectable(strSheet.c_str(), strSheet == Object.strSheet))
				Object.strSheet = strSheet;
		}
		ImGui::EndCombo();
	}
	ImGui::DragFloat2("Pos", &Object.fX, 1.f, -5000.f, 5000.f, "%.0f");
	ImGui::DragInt("Frame (-1 none)", &Object.iFrame, 0.1f, -1, 99);
	ImGui::DragInt2("Anim (-1 none)", &Object.iAnimStart, 0.1f, -1, 99);
	ImGui::DragFloat("Fps", &Object.fFps, 0.1f, 0.f, 60.f, "%.1f");

	int32_t iLayer = static_cast<int32_t>(Object.eLayer);
	if (ImGui::Combo("Layer", &iLayer, "back (behind actors)\0sort (depth sort)\0front (over actors)\0"))
		Object.eLayer = static_cast<MAP_OBJECT::LAYER>(iLayer);
	if (MAP_OBJECT::LAYER::SORT == Object.eLayer)
		ImGui::DragFloat("Sort Y (-1 auto)", &Object.fSortY, 1.f, -1.f, 2000.f, "%.0f");
	ImGui::InputInt("Closed Frame (-1 none)", &Object.iClosedFrame);
	ImGui::InputInt("Open Frame (-1 none)", &Object.iOpenFrame);
	ImGui::Checkbox("Additive", &Object.isAdditive);

	if (ImGui::Button("Duplicate"))
	{
		MAP_OBJECT Copy = Object;
		Copy.fX += 20.f;
		Copy.fY += 20.f;
		Objects.push_back(Copy);
		m_iSelectedObject = static_cast<int32_t>(Objects.size()) - 1;
	}
	ImGui::SameLine();
	if (ImGui::Button("Delete"))
	{
		Objects.erase(Objects.begin() + m_iSelectedObject);
		m_iSelectedObject = -1;
	}
	/* BACK끼리는 목록 순서 = 그리는 순서 */
	ImGui::SameLine();
	if (ImGui::ArrowButton("##up", ImGuiDir_Up) && m_iSelectedObject > 0)
	{
		swap(Objects[m_iSelectedObject], Objects[m_iSelectedObject - 1]);
		--m_iSelectedObject;
	}
	ImGui::SameLine();
	if (ImGui::ArrowButton("##down", ImGuiDir_Down) && m_iSelectedObject >= 0 && m_iSelectedObject + 1 < static_cast<int32_t>(Objects.size()))
	{
		swap(Objects[m_iSelectedObject], Objects[m_iSelectedObject + 1]);
		++m_iSelectedObject;
	}
	ImGui::SameLine();
	ImGui::TextDisabled("draw order");

	ImGui::PopID();
}

void CLevel_Field::Update_ObjectDrag()
{
	if (!m_isEditObjects || !m_pBackGround)
		return;

	ImGuiIO& IO = ImGui::GetIO();
	/* 화면 → 월드: 스냅된 카메라 위치 + 화면 좌표 / 확대 비율 */
	const float2_t vCamera = m_pCamera->Get_Camera().Get_SnappedPos();
	const float2_t vMouse(vCamera.x + IO.MousePos.x / m_pCamera->Get_Camera().Get_ScaleX(), vCamera.y + IO.MousePos.y / m_pCamera->Get_Camera().Get_ScaleY());

	vector<MAP_OBJECT>& Objects = m_pBackGround->Get_Objects();

	if (!IO.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		m_iSelectedObject = m_pBackGround->Pick_Object(vMouse.x, vMouse.y);
		m_isDraggingObject = m_iSelectedObject >= 0;
		if (m_isDraggingObject)
			m_vDragOffset = float2_t(vMouse.x - Objects[m_iSelectedObject].fX, vMouse.y - Objects[m_iSelectedObject].fY);
	}

	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		m_isDraggingObject = false;

	if (m_isDraggingObject && m_iSelectedObject >= 0 && m_iSelectedObject < static_cast<int32_t>(Objects.size()))
	{
		/* 월드 정수 픽셀로 맞춘다 (1배 렌더 타깃에서 번지지 않게) */
		Objects[m_iSelectedObject].fX = roundf(vMouse.x - m_vDragOffset.x);
		Objects[m_iSelectedObject].fY = roundf(vMouse.y - m_vDragOffset.y);
	}
}

void CLevel_Field::Render_MapEditOverlay()
{
	if (!m_isEditObjects || !m_pBackGround)
		return;

	ImDrawList* pDrawList = ImGui::GetBackgroundDrawList();
	auto Draw_Rect = [&](f32_t fLeft, f32_t fTop, f32_t fRight, f32_t fBottom, ImU32 iColor, f32_t fThickness) {
		const float2_t vMin = m_pCamera->Get_Camera().To_Screen(fLeft, fTop), vMax = m_pCamera->Get_Camera().To_Screen(fRight, fBottom);
		pDrawList->AddRect(ImVec2(vMin.x, vMin.y), ImVec2(vMax.x, vMax.y), iColor, 0.f, 0, fThickness);
	};

	/* 바닥 범위 (초록), 포탈 (보라) */
	Draw_Rect(g_fFloorLeft, g_fFloorTop, g_fFloorRight, g_fFloorBottom, IM_COL32(80, 255, 120, 160), 1.f);
	for (auto& Portal : m_Data.Portals)
	{
		Draw_Rect(Portal.fBox[0], Portal.fBox[1], Portal.fBox[2], Portal.fBox[3], IM_COL32(200, 100, 255, 255), 2.f);
		const float2_t vText = m_pCamera->Get_Camera().To_Screen(Portal.fBox[0], Portal.fBox[1]);
		pDrawList->AddText(ImVec2(vText.x + 2.f, vText.y - 16.f), IM_COL32(200, 100, 255, 255), Get_LevelName(Portal.eTo));
	}
	/* 방 게이트 바닥 영역 (파티원 전원의 발이 이 안이면 다음 방) */
	if (m_Data.hasGate)
	{
		Draw_Rect(m_Data.fGateBox[0], m_Data.fGateBox[1], m_Data.fGateBox[2], m_Data.fGateBox[3], IM_COL32(255, 200, 60, 255), 2.f);
		const float2_t vText = m_pCamera->Get_Camera().To_Screen(m_Data.fGateBox[0], m_Data.fGateBox[1]);
		pDrawList->AddText(ImVec2(vText.x + 2.f, vText.y - 16.f), IM_COL32(255, 200, 60, 255), "gate");
	}

	/* 오브젝트 테두리 (고른 것은 노란색 + 번호) */
	const auto& Objects = m_pBackGround->Get_Objects();
	for (uint32_t i = 0; i < Objects.size(); ++i)
	{
		float4_t vRect{};
		if (!m_pBackGround->Get_ObjectRect(i, vRect))
			continue;
		const bool_t isSelected = static_cast<int32_t>(i) == m_iSelectedObject;
		Draw_Rect(vRect.x, vRect.y, vRect.z, vRect.w, isSelected ? IM_COL32(255, 230, 60, 255) : IM_COL32(255, 255, 255, 70), isSelected ? 2.f : 1.f);
		if (isSelected)
		{
			const float2_t vText = m_pCamera->Get_Camera().To_Screen(vRect.x, vRect.y);
			char szText[96] = {};
			sprintf_s(szText, "%u %s (%.0f, %.0f)", i, Objects[i].strSheet.c_str(), Objects[i].fX, Objects[i].fY);
			pDrawList->AddText(ImVec2(vText.x + 2.f, vText.y + 2.f), IM_COL32(255, 230, 60, 255), szText);
		}
	}
}

#endif // USE_IMGUI
