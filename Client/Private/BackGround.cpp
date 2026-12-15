#include "BackGround.h"

#include "GameInstance.h"

CBackGround::CBackGround(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CGameObject { pDevice, pContext }
{
}

CBackGround::~CBackGround()
{
}

HRESULT CBackGround::Initialize_Prototype()
{
	return S_OK;
}

HRESULT CBackGround::Initialize(void* pArg)
{
	if (FAILED(__super::Initialize(pArg)))
		return E_FAIL;

	if (nullptr == pArg)
		return E_FAIL;

	const BACKGROUND_DESC* pDesc = static_cast<BACKGROUND_DESC*>(pArg);
	if (nullptr == pDesc->pData)
		return E_FAIL;

	Set_Map(*pDesc->pData);

	/* 시트마다 컴포넌트 하나 (레이어·오브젝트가 이름으로 찾는다. 텍스처는 프로토타입과 공유) */
	for (const string& strSheet : pDesc->pData->Get_SheetNames())
	{
		const wstring_t strSheetW = To_Wide(strSheet);
		shared_ptr<CSpriteSheet> pSheet = { nullptr };
		if (FAILED(__super::Add_Component(pDesc->iLevel, TEXT("Prototype_Component_SpriteSheet_Map_") + strSheetW,
			TEXT("Com_Sprite_") + strSheetW, pSheet)))
			return E_FAIL;
		m_Sheets[strSheet] = pSheet;
	}

	return S_OK;
}

void CBackGround::Set_Map(const FIELD_DATA& Data)
{
	m_Layers = Data.Layers;
	m_Objects = Data.Objects;
	m_fMapWidth = Data.fWidth;
	m_isGateClosed = true;
}

void CBackGround::Update(f32_t fTimeDelta)
{
	m_fTime += fTimeDelta;
	m_fGateOpenTime = m_isGateClosed ? 0.f : m_fGateOpenTime + fTimeDelta;
}

void CBackGround::Late_Update(f32_t fTimeDelta)
{
	CGameInstance::Get().Add_RenderObject(RENDERGROUP::BACKGROUND, static_pointer_cast<CGameObject>(shared_from_this()));
}

HRESULT CBackGround::Render()
{
	/* 카메라 위치는 파이프라인에서 (카메라 객체를 가리키지 않음: 레벨이 바뀌는 프레임에는 카메라가 먼저 지워지고
	   이 오브젝트는 렌더 목록 덕분에 한 번 더 그려진다) */
	const f32_t fCameraX = CGameInstance::Get().Get_CamPosition()->x;

	for (auto& Layer : m_Layers)
	{
		if (const CSpriteSheet* pSheet = Find_Sheet(Layer.strSheet))
			Draw_Layer(Layer, *pSheet, fCameraX);
	}

	/* 오브젝트: 같은 그룹 안에서는 목록 순서대로 (BACK끼리는 뒤에 적힌 것이 앞) */
	for (auto& Object : m_Objects)
	{
		if (const CSpriteSheet* pSheet = Find_Sheet(Object.strSheet))
			Draw_Object(Object, *pSheet);
	}

	return S_OK;
}

const CSpriteSheet* CBackGround::Find_Sheet(const string& strSheet) const
{
	auto iter = m_Sheets.find(strSheet);
	return m_Sheets.end() == iter ? nullptr : iter->second.get();
}

f32_t CBackGround::Get_SortY(const MAP_OBJECT& Object, const CSpriteSheet& Sheet) const
{
	if (MAP_OBJECT::LAYER::FRONT == Object.eLayer)
		return 1e6f;
	if (Object.fSortY >= 0.f)
		return Object.fSortY;

	/* 기본: 기본 프레임(없으면 애니메이션 첫 프레임) 아래쪽 = 땅에 닿는 선 */
	const int32_t iFrame = Object.iFrame >= 0 ? Object.iFrame : max(Object.iAnimStart, 0);
	const CSpriteSheet::SPRITE_FRAME* pFrame = Sheet.Get_Frame(static_cast<uint32_t>(iFrame));
	return pFrame ? Object.fY + pFrame->vOffset.y + pFrame->vSize.y : Object.fY;
}

void CBackGround::Draw_Object(const MAP_OBJECT& Object, const CSpriteSheet& Sheet) const
{
	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.vFootPos = float2_t(Object.fX, Object.fY);	/* 기준점 (0, 0) = 캔버스 왼쪽 위 */
	DrawDesc.eGroup = MAP_OBJECT::LAYER::BACK == Object.eLayer ? RENDERGROUP::BACKGROUND : RENDERGROUP::ACTOR;
	DrawDesc.fSortY = Get_SortY(Object, Sheet);
	DrawDesc.ePass = Object.isAdditive ? SPRITE_PASS::ADDITIVE : SPRITE_PASS::NORMAL;

	if (Object.iFrame >= 0)
	{
		DrawDesc.iFrame = static_cast<uint32_t>(Object.iFrame);
		Sheet.Draw(DrawDesc);
	}

	if (Object.iAnimStart >= 0 && Object.iAnimEnd >= Object.iAnimStart)
	{
		const int32_t iLength = Object.iAnimEnd - Object.iAnimStart + 1;
		const int32_t iStep = static_cast<int32_t>(m_fTime * max(Object.fFps, 0.f));
		DrawDesc.iFrame = static_cast<uint32_t>(Object.iAnimStart + iStep % iLength);
		Sheet.Draw(DrawDesc);
	}

	/* 닫힌 게이트: 같은 캔버스 자리에 쇠창살 프레임을 위에 (같은 정렬 y → 넣은 순서대로 아치 다음) */
	if (m_isGateClosed && Object.iClosedFrame >= 0)
	{
		DrawDesc.iFrame = static_cast<uint32_t>(Object.iClosedFrame);
		Sheet.Draw(DrawDesc);
	}

	/* 열린 게이트: 아치 글자 빛을 가산으로 깜빡임 (밝기 0.35 ~ 1, 초당 1.5번) */
	if (!m_isGateClosed && Object.iOpenFrame >= 0)
	{
		constexpr f32_t BLINK_HZ = 1.5f;
		const f32_t fWave = 0.5f + 0.5f * sinf(m_fGateOpenTime * BLINK_HZ * XM_2PI);
		DrawDesc.iFrame = static_cast<uint32_t>(Object.iOpenFrame);
		DrawDesc.ePass = SPRITE_PASS::ADDITIVE;
		DrawDesc.vColor = float4_t(1.f, 1.f, 1.f, 0.35f + 0.65f * fWave);
		Sheet.Draw(DrawDesc);
	}
}

bool_t CBackGround::Get_ObjectRect(uint32_t iIndex, float4_t& vOutRect) const
{
	if (iIndex >= m_Objects.size())
		return false;

	const MAP_OBJECT& Object = m_Objects[iIndex];
	const CSpriteSheet* pSheet = Find_Sheet(Object.strSheet);
	if (!pSheet)
		return false;

	bool_t isFound = false;
	for (int32_t iFrame : { Object.iFrame, Object.iAnimStart })
	{
		const CSpriteSheet::SPRITE_FRAME* pFrame = iFrame >= 0 ? pSheet->Get_Frame(static_cast<uint32_t>(iFrame)) : nullptr;
		if (!pFrame || pFrame->vSize.x <= 0.f)
			continue;

		const float4_t vRect(Object.fX + pFrame->vOffset.x, Object.fY + pFrame->vOffset.y,
			Object.fX + pFrame->vOffset.x + pFrame->vSize.x, Object.fY + pFrame->vOffset.y + pFrame->vSize.y);
		if (!isFound)
			vOutRect = vRect;
		else
			vOutRect = float4_t(min(vOutRect.x, vRect.x), min(vOutRect.y, vRect.y), max(vOutRect.z, vRect.z), max(vOutRect.w, vRect.w));
		isFound = true;
	}

	return isFound;
}

int32_t CBackGround::Pick_Object(f32_t fWorldX, f32_t fWorldY) const
{
	/* 앞에 그려지는 순서: FRONT > SORT(정렬 y 큰 것) > BACK(목록 뒤쪽). 그 점을 덮는 것 중 가장 앞 */
	int32_t iBest = -1;
	f32_t fBestKey = -FLT_MAX;
	for (uint32_t i = 0; i < m_Objects.size(); ++i)
	{
		float4_t vRect{};
		if (!Get_ObjectRect(i, vRect) || fWorldX < vRect.x || fWorldX > vRect.z || fWorldY < vRect.y || fWorldY > vRect.w)
			continue;

		const MAP_OBJECT& Object = m_Objects[i];
		const f32_t fKey = MAP_OBJECT::LAYER::BACK == Object.eLayer
			? static_cast<f32_t>(i) - 1e7f
			: Get_SortY(Object, *Find_Sheet(Object.strSheet)) + static_cast<f32_t>(i) * 1e-3f;
		if (fKey > fBestKey)
		{
			fBestKey = fKey;
			iBest = static_cast<int32_t>(i);
		}
	}
	return iBest;
}

void CBackGround::Draw_Layer(const MAP_LAYER& Layer, const CSpriteSheet& Sheet, f32_t fCameraX) const
{
	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.eGroup = RENDERGROUP::BACKGROUND;
	DrawDesc.ePass = Layer.isAdditive ? SPRITE_PASS::ADDITIVE : SPRITE_PASS::NORMAL;

	/* 시차: 카메라가 fCameraX만큼 갈 때 이 레이어는 fCameraX * parallax만큼만 지나가 보이도록,
	   월드 위치를 fCameraX * (1 - parallax)만큼 같이 밀어 둔다 (뷰 행렬이 fCameraX를 빼므로) */
	const f32_t fShift = fCameraX * (1.f - Layer.fParallax);
	/* 보이는 월드 폭 = 1배 렌더 타깃 폭. 확대하면 줄어든다 */
	const f32_t fViewWidth = CGameInstance::Get().Get_PixelScreenSize().x;
	const f32_t fViewLeft = fCameraX, fViewRight = fCameraX + fViewWidth;
	const uint32_t iNumFrames = static_cast<uint32_t>(Layer.Frames.size());

	if (Layer.fStep <= 0.f)
	{
		DrawDesc.iFrame = Layer.Frames[0];
		DrawDesc.vFootPos = float2_t(Layer.fX + fShift, Layer.fY);
		Sheet.Draw(DrawDesc);
		return;
	}

	/* 반복: 화면에 걸치는 장만 그린다. 한 장 폭은 간격으로 어림 (프레임 오프셋만큼 한 장 더 여유) */
	const f32_t fStart = Layer.fX + fShift;
	const int32_t iFirst = max(0, static_cast<int32_t>(floorf((fViewLeft - fStart) / Layer.fStep)) - 1);
	for (int32_t i = iFirst; ; ++i)
	{
		if (Layer.iCount > 0 && static_cast<uint32_t>(i) >= Layer.iCount)
			break;

		const f32_t fX = fStart + Layer.fStep * static_cast<f32_t>(i);
		if (fX >= fViewRight)
			break;
		/* 반복 개수를 정하지 않으면 맵 폭(시차를 뺀 이 레이어가 보여야 하는 폭)까지만 */
		if (0 == Layer.iCount && fX - fShift >= m_fMapWidth)
			break;

		DrawDesc.iFrame = Layer.Frames[i % iNumFrames];
		DrawDesc.vFootPos = float2_t(fX, Layer.fY);
		Sheet.Draw(DrawDesc);
	}
}

unique_ptr<CBackGround> CBackGround::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
{
	auto pInstance = unique_ptr<CBackGround>(new CBackGround(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype()))
	{
		MSG_BOX("Failed to Created : CBackGround");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CBackGround::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CBackGround>(new CBackGround(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned : CBackGround");
		return nullptr;
	}

	return pInstance;
}
