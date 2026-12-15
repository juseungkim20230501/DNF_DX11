#include "DungeonResult.h"

#include "GameInstance.h"

namespace
{
	/* ui/result (원작 sprite_interface result.img) */
	constexpr uint32_t FRAME_BACK = 0;				/* 640x480 배경 (안쪽 판 126,60 ~ 513,407) */
	constexpr uint32_t FRAME_TITLE = 1;				/* "Results" */
	constexpr uint32_t FRAME_DIGIT = 3;				/* 3~12: 큰 숫자 0~9 */
	constexpr uint32_t FRAME_MINUTE = 23, FRAME_SECOND = 24;	/* ' " */
	constexpr uint32_t FRAME_RANK_LABEL = 27;		/* "rank" */
	constexpr uint32_t FRAME_GRADE = 28;			/* 28~36: F E D C B A S SS SSS */
	constexpr uint32_t FRAME_PLACE = 37;			/* 37~40: 1st 2nd 3rd 4th */
	constexpr uint32_t FRAME_LABEL_TIME = 41;		/* "플레이시간:" */
	constexpr uint32_t FRAME_LABEL_TAKEN = 45;		/* "받은데미지:" */
	constexpr f32_t BACK_W = 640.f, BACK_H = 480.f;

	constexpr f32_t GRADE_SHOW_TIME = 0.5f;			/* 열린 뒤 메달이 찍히는 시각 */
	constexpr f32_t GRADE_POP_TIME = 0.2f;
	constexpr f32_t GRADE_POP_SCALE = 1.8f;

	/* 등급 기준: 40초 안·안 맞음 = SSS, 20초 늦을 때마다 / 200 맞을 때마다 한 단계 내려감 */
	constexpr f32_t GRADE_BASE_TIME = 40.f, GRADE_TIME_STEP = 20.f;
	constexpr f32_t GRADE_TAKEN_STEP = 200.f;
}

CDungeonResult::CDungeonResult(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CUIObject { pDevice, pContext }
{
}

CDungeonResult::CDungeonResult(const CDungeonResult& Prototype)
	: CUIObject { Prototype }
{
}

CDungeonResult::~CDungeonResult()
{
}

HRESULT CDungeonResult::Initialize_Prototype()
{
	if (FAILED(__super::Initialize_Prototype()))
		return E_FAIL;

	return S_OK;
}

HRESULT CDungeonResult::Initialize(void* pArg)
{
	UIOBJECT_DESC Desc{};
	Desc.isVisible = false;
	Desc.fFadeTime = 0.3f;
	if (FAILED(__super::Initialize(&Desc)))
		return E_FAIL;

	const uint32_t iStatic = ETOUI(LEVEL::STATIC);
	if (FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_SpriteSheet_UI_result"), TEXT("Com_Sprite_Result"), m_pSheetCom)) ||
		FAILED(__super::Add_Component(iStatic, TEXT("Prototype_Component_Font"), TEXT("Com_Font"), m_pFontCom)))
		return E_FAIL;

	return S_OK;
}

uint32_t CDungeonResult::Calc_Grade(f32_t fTime, uint32_t iTaken)
{
	const int32_t iTimeDrop = static_cast<int32_t>(max(0.f, fTime - GRADE_BASE_TIME) / GRADE_TIME_STEP);
	const int32_t iTakenDrop = static_cast<int32_t>(iTaken / GRADE_TAKEN_STEP);
	return static_cast<uint32_t>(clamp(8 - iTimeDrop - iTakenDrop, 0, 8));
}

void CDungeonResult::Open(const CNetSync::DUNGEON_RESULT& Mine, f32_t fShowTime)
{
	m_tMine = Mine;
	m_iGrade = Calc_Grade(Mine.fTime, Mine.iTaken);
	m_fShowTime = fShowTime;
	m_fTime = 0.f;
	m_isDone = false;
	Add_Result(Mine);
	Set_Visible(true);
	Ignore_CurrentClick();
	CGameInstance::Get().Play_Sound("ui_result");
}

void CDungeonResult::Add_Result(const CNetSync::DUNGEON_RESULT& Result)
{
	auto iter = find_if(m_Results.begin(), m_Results.end(), [&](const CNetSync::DUNGEON_RESULT& R) { return R.iID == Result.iID; });
	if (m_Results.end() != iter)
		*iter = Result;
	else
		m_Results.push_back(Result);

	/* 준 데미지 순 → 1st~4th */
	stable_sort(m_Results.begin(), m_Results.end(),
		[](const CNetSync::DUNGEON_RESULT& A, const CNetSync::DUNGEON_RESULT& B) { return A.iDamage > B.iDamage; });
}

void CDungeonResult::Update(f32_t fTimeDelta)
{
	__super::Update(fTimeDelta);
	if (!Is_Visible() || m_isDone)
		return;

	/* 메달이 찍히는 순간 소리 */
	if (m_fTime < GRADE_SHOW_TIME && m_fTime + fTimeDelta >= GRADE_SHOW_TIME)
		CGameInstance::Get().Play_Sound("ui_rank");
	m_fTime += fTimeDelta;

	/* 메달이 찍힌 뒤에만 넘길 수 있다 (바로 넘어가 결과를 못 보는 것 방지) */
	CGameInstance& GameInstance = CGameInstance::Get();
	const bool_t isSkip = m_fTime > GRADE_SHOW_TIME + GRADE_POP_TIME &&
		(GameInstance.Key_Down(DIK_RETURN) || GameInstance.Key_Down(DIK_SPACE) || GameInstance.Key_Down(DIK_NUMPADENTER) || Is_MouseReleased());
	if (isSkip || m_fTime >= m_fShowTime)
		m_isDone = true;
}

f32_t CDungeonResult::Measure_Number(uint32_t iValue) const
{
	const string strDigits = to_string(iValue);
	f32_t fW = 0.f;
	for (char c : strDigits)
		if (const CSpriteSheet::SPRITE_FRAME* pFrame = m_pSheetCom->Get_Frame(FRAME_DIGIT + (c - '0')))
			fW += pFrame->vSize.x;
	return fW;
}

f32_t CDungeonResult::Draw_Number(uint32_t iValue, f32_t fX, f32_t fY) const
{
	const string strDigits = to_string(iValue);
	for (char c : strDigits)
	{
		const uint32_t iFrame = FRAME_DIGIT + (c - '0');
		Draw_Frame(*m_pSheetCom, iFrame, fX, fY);
		if (const CSpriteSheet::SPRITE_FRAME* pFrame = m_pSheetCom->Get_Frame(iFrame))
			fX += pFrame->vSize.x;
	}
	return fX;
}

HRESULT CDungeonResult::Render()
{
	const float2_t vView = Get_ViewSize();
	const f32_t fBX = floorf((vView.x - BACK_W) * 0.5f), fBY = floorf((vView.y - BACK_H) * 0.5f);

	Draw_Frame(*m_pSheetCom, FRAME_BACK, fBX, fBY);
	Draw_Frame(*m_pSheetCom, FRAME_TITLE, fBX + 264.f, fBY + 4.f);

	/* 플레이 시간: 분' 초" */
	Draw_Frame(*m_pSheetCom, FRAME_LABEL_TIME, fBX + 300.f, fBY + 92.f);
	{
		const uint32_t iTotal = static_cast<uint32_t>(m_tMine.fTime);
		f32_t fX = Draw_Number(iTotal / 60, fBX + 300.f, fBY + 114.f);
		Draw_Frame(*m_pSheetCom, FRAME_MINUTE, fX + 1.f, fBY + 113.f);
		fX += 12.f;
		if (iTotal % 60 < 10)
			fX = Draw_Number(0, fX, fBY + 114.f);
		fX = Draw_Number(iTotal % 60, fX, fBY + 114.f);
		Draw_Frame(*m_pSheetCom, FRAME_SECOND, fX + 1.f, fBY + 113.f);
	}

	/* 받은 데미지 */
	Draw_Frame(*m_pSheetCom, FRAME_LABEL_TAKEN, fBX + 300.f, fBY + 154.f);
	Draw_Number(m_tMine.iTaken, fBX + 300.f, fBY + 176.f);

	/* 등급: "rank" + 메달 (잠깐 뒤 크게 찍혔다가 제 크기로) */
	Draw_Frame(*m_pSheetCom, FRAME_RANK_LABEL, fBX + 146.f, fBY + 72.f);
	if (m_fTime >= GRADE_SHOW_TIME)
	{
		const f32_t t = min(1.f, (m_fTime - GRADE_SHOW_TIME) / GRADE_POP_TIME);
		const f32_t fScale = GRADE_POP_SCALE + (1.f - GRADE_POP_SCALE) * t;
		const f32_t fCX = fBX + 140.f + 70.5f, fCY = fBY + 106.f + 71.f;
		const f32_t fHalfW = 70.5f * fScale, fHalfH = 71.f * fScale;
		Draw_Stretch(*m_pSheetCom, FRAME_GRADE + m_iGrade, float4_t(fCX - fHalfW, fCY - fHalfH, fCX + fHalfW, fCY + fHalfH), float4_t(1.f, 1.f, 1.f, t));
	}

	/* 파티원 줄 (혼자여도 내 줄 하나) */
	const CNetSync& Net = CNetSync::Get();
	const float4_t vGray(0.7f, 0.7f, 0.7f, 1.f);
	f32_t fY = fBY + 266.f;
	Draw_Text(*m_pFontCom, "준 데미지", fBX + 420.f, fY, vGray, CBitmapFont::ALIGN::RIGHT);
	Draw_Text(*m_pFontCom, "히트", fBX + 495.f, fY, vGray, CBitmapFont::ALIGN::RIGHT);
	fY += 22.f;
	for (size_t i = 0; i < m_Results.size() && i < 4; ++i, fY += 28.f)
	{
		const CNetSync::DUNGEON_RESULT& R = m_Results[i];
		const bool_t isMine = (R.iID == m_tMine.iID);
		const float4_t vColor = isMine ? float4_t(1.f, 0.9f, 0.5f, 1.f) : float4_t(1.f, 1.f, 1.f, 1.f);
		Draw_Frame(*m_pSheetCom, FRAME_PLACE + static_cast<uint32_t>(i), fBX + 140.f, fY);
		Draw_Text(*m_pFontCom, isMine ? Net.Get_MyName() : Net.Get_Name(R.iID), fBX + 200.f, fY + 3.f, vColor);
		Draw_Text(*m_pFontCom, to_string(R.iDamage), fBX + 420.f, fY + 3.f, vColor, CBitmapFont::ALIGN::RIGHT);
		Draw_Text(*m_pFontCom, to_string(R.iHits), fBX + 495.f, fY + 3.f, vColor, CBitmapFont::ALIGN::RIGHT);
	}

	/* 남은 시간 */
	const int32_t iLeft = static_cast<int32_t>(ceilf(max(0.f, m_fShowTime - m_fTime)));
	Draw_Text(*m_pFontCom, to_string(iLeft) + "초 뒤 마을로 돌아갑니다 (Enter)", fBX + BACK_W * 0.5f, fBY + 416.f,
		float4_t(0.85f, 0.85f, 0.85f, 1.f), CBitmapFont::ALIGN::CENTER);

	return S_OK;
}

unique_ptr<CDungeonResult> CDungeonResult::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CDungeonResult>(new CDungeonResult(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CDungeonResult");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CDungeonResult::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CDungeonResult>(new CDungeonResult(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CDungeonResult");
		return nullptr;
	}

	return pInstance;
}
