#include "Prototype_Manager.h"

CPrototype_Manager::CPrototype_Manager()
{
}

CPrototype_Manager::~CPrototype_Manager()
{
}

HRESULT CPrototype_Manager::Initialize(uint32_t iNumLevels)
{
    if (m_pPrototypes)
        return E_FAIL;

    m_pPrototypes = unique_ptr<PROTOTYPES[]>(new PROTOTYPES[iNumLevels]);

    m_iNumLevels = iNumLevels;

    return S_OK;
}

HRESULT CPrototype_Manager::Add_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, unique_ptr<CPrototype> pPrototype)
{
    /* 만들다 실패한 원본(Create가 nullptr)은 넣지 않는다 */
    if (!m_pPrototypes ||
        iLevelIndex >= m_iNumLevels ||
        !pPrototype)
        return E_FAIL;

    unique_lock<shared_mutex> Lock(m_Mutex);

    if (!m_pPrototypes[iLevelIndex].emplace(strPrototypeTag, move(pPrototype)).second)
        return E_FAIL;      /* 같은 이름이 이미 있음 */

    return S_OK;
}

bool_t CPrototype_Manager::Has_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag)
{
    if (!m_pPrototypes ||
        iLevelIndex >= m_iNumLevels)
        return false;

    shared_lock<shared_mutex> Lock(m_Mutex);

    return nullptr != Find_Prototype(iLevelIndex, strPrototypeTag);
}

shared_ptr<CPrototype> CPrototype_Manager::Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg)
{
    if (!m_pPrototypes ||
        iLevelIndex >= m_iNumLevels)
        return nullptr;

    CPrototype* pPrototype = { nullptr };
    {
        shared_lock<shared_mutex> Lock(m_Mutex);
        pPrototype = Find_Prototype(iLevelIndex, strPrototypeTag);
    }

    if (!pPrototype)
        return nullptr;

    return pPrototype->Clone(pArg);
}

HRESULT CPrototype_Manager::Clear(uint32_t iClearLevelID)
{
    if (!m_pPrototypes ||
        iClearLevelID >= m_iNumLevels)
        return E_FAIL;

    unique_lock<shared_mutex> Lock(m_Mutex);

    m_pPrototypes[iClearLevelID].clear();

    return S_OK;
}

CPrototype* CPrototype_Manager::Find_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag)
{
    auto iter = m_pPrototypes[iLevelIndex].find(strPrototypeTag);

    if (iter == m_pPrototypes[iLevelIndex].end())
        return nullptr;

    return iter->second.get();
}

unique_ptr<CPrototype_Manager> CPrototype_Manager::Create(uint32_t iNumLevels)
{
    auto pInstance = unique_ptr<CPrototype_Manager>(new CPrototype_Manager());

    if (FAILED(pInstance->Initialize(iNumLevels)))
    {
        MSG_BOX("Failed to Created : CPrototype_Mananger");
        return nullptr;
    }

    return pInstance;
}