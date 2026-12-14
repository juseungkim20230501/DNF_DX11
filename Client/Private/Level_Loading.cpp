#include "Level_Loading.h"
#include "Loader.h"

#include "Level_Field.h"
#include "FieldData.h"
#include "GameInstance.h"

CLevel_Loading::CLevel_Loading(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CLevel { pDevice, pContext }
{
}

CLevel_Loading::~CLevel_Loading()
{
}

HRESULT CLevel_Loading::Initialize(LEVEL eNextLevelID, LEVEL ePrevLevelID)
{
	if (FAILED(__super::Initialize()))
		return E_FAIL;

	m_eNextLevelID = eNextLevelID;
	m_ePrevLevelID = ePrevLevelID;

	return S_OK;
}

void CLevel_Loading::Update(f32_t fTimeDelta)
{
	/* 로더 스레드는 이 레벨이 현재 레벨이 된 뒤(첫 Update)에 시작한다.
	   Create 안에서 시작하면 Change_Level이 이전 레벨 리소스를 지우는 동안 로더 스레드가 프로토타입을 추가해서 겹친다 */
	if (!m_pLoader)
	{
		m_pLoader = CLoader::Create(m_pDevice, m_pContext, m_eNextLevelID);
		if (!m_pLoader)
			MSG_BOX("Failed to Create Loader");
		return;
	}

	if (m_pLoader->Finished())
	{
		unique_ptr<CLevel> pNewLevel = { nullptr };

		if (Is_FieldLevel(m_eNextLevelID))
			pNewLevel = CLevel_Field::Create(m_pDevice, m_pContext, m_eNextLevelID, m_ePrevLevelID);

		if (!pNewLevel)
			return;

		if (FAILED(CGameInstance::Get().Change_Level(ETOUI(m_eNextLevelID), move(pNewLevel))))
		{
			MSG_BOX("Failed to Change Level");
			return;
		}

		return;
	}

	__super::Update(fTimeDelta);
}

HRESULT CLevel_Loading::Render()
{
	if (FAILED(__super::Render()))
		return E_FAIL;

#ifdef _DEBUG
	if (m_pLoader)
		m_pLoader->Print_Text();
#endif // _DEBUG

	return S_OK;
}

unique_ptr<CLevel_Loading> CLevel_Loading::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, LEVEL eNextLevelID, LEVEL ePrevLevelID)
{
	auto pInstance = unique_ptr<CLevel_Loading>(new CLevel_Loading(pDevice, pContext));

	if (FAILED(pInstance->Initialize(eNextLevelID, ePrevLevelID)))
	{
		MSG_BOX("Failed to Created : CLevel_Loading");
		return nullptr;
	}

	return pInstance;
}
