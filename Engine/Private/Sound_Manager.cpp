#include "Sound_Manager.h"

#include "FMOD/fmod.hpp"
#include "JsonUtil.h"
#include "GameInstance.h"

CSound_Manager::CSound_Manager()
{
}

CSound_Manager::~CSound_Manager()
{
	for (auto& Pair : m_Banks)
		for (FMOD::Sound* pSound : Pair.second.Sounds)
			pSound->release();
	m_Banks.clear();

	for (uint32_t i = ETOUI(GROUP::BGM); i < ETOUI(GROUP::END); ++i)
		if (m_pGroups[i])
			m_pGroups[i]->release();

	if (m_pSystem)
	{
		m_pSystem->close();
		m_pSystem->release();
	}
}

HRESULT CSound_Manager::Initialize()
{
	if (FMOD_OK != FMOD::System_Create(&m_pSystem))
		return E_FAIL;

	m_pSystem->setDSPBufferSize(512, 2);

	/* 동시 채널 128: 몬스터가 많아도 FMOD가 우선순위로 알아서 빼지만, 묶음별 상한(iMaxVoices)으로 먼저 줄인다 */
	if (FMOD_OK != m_pSystem->init(128, FMOD_INIT_NORMAL, nullptr))
		return E_FAIL;

	if (FMOD_OK != m_pSystem->getMasterChannelGroup(&m_pGroups[ETOUI(GROUP::MASTER)]) ||
		FMOD_OK != m_pSystem->createChannelGroup("BGM", &m_pGroups[ETOUI(GROUP::BGM)]) ||
		FMOD_OK != m_pSystem->createChannelGroup("SFX", &m_pGroups[ETOUI(GROUP::SFX)]))
		return E_FAIL;

	return S_OK;
}

HRESULT CSound_Manager::Load_Sound(const string& strTag, const string& strFilePath, bool_t isStream, f32_t fVolume, uint32_t iMaxVoices, f32_t fMinGap)
{
	/* 파일 읽기(오래 걸림)는 잠그지 않고 하고, 목록에 넣을 때만 잠근다 */
	FMOD::Sound* pSound = { nullptr };
	const FMOD_MODE eMode = FMOD_2D | (isStream ? FMOD_LOOP_NORMAL | FMOD_CREATESTREAM : FMOD_LOOP_OFF | FMOD_CREATESAMPLE);
	if (FMOD_OK != m_pSystem->createSound(strFilePath.c_str(), eMode, nullptr, &pSound))
		return E_FAIL;

	unique_lock<shared_mutex> Lock(m_Mutex);
	SOUND_BANK& Bank = m_Banks[strTag];
	Bank.Sounds.push_back(pSound);
	Bank.fVolume = fVolume;
	Bank.iMaxVoices = max(1u, iMaxVoices);
	Bank.isStream = isStream;
	Bank.fMinGap = max(0.f, fMinGap);
	return S_OK;
}

HRESULT CSound_Manager::Load_SoundBank(const wstring_t& strJsonPath, const string& strFolder)
{
	json_t Json;
	if (!Json_Load(strJsonPath, Json))
		return E_FAIL;

	HRESULT hr = S_OK;
	for (auto& [strTag, Item] : Json.items())
	{
		if (!Item.is_object() || !Item.contains("files"))
			continue;
		const f32_t fVolume = Item.value("volume", 1.f);
		const uint32_t iMax = Item.value("max", 4u);
		const bool_t isStream = Item.value("stream", false);
		const f32_t fGap = Item.value("gap", 0.f);
		for (auto& File : Item["files"])
		{
			/* 파일 하나가 없어도 나머지는 읽는다 (없는 소리는 재생할 때 조용히 무시) */
			if (FAILED(Load_Sound(strTag, strFolder + File.get<string>(), isStream, fVolume, iMax, fGap)))
				hr = E_FAIL;
		}
	}
	return hr;
}

bool_t CSound_Manager::Has_Sound(const string& strTag) const
{
	shared_lock<shared_mutex> Lock(m_Mutex);
	return m_Banks.end() != m_Banks.find(strTag);
}

CSound_Manager::SOUND_BANK* CSound_Manager::Find_Bank(const string& strTag)
{
	auto iter = m_Banks.find(strTag);
	return m_Banks.end() == iter ? nullptr : &iter->second;
}

FMOD::Channel* CSound_Manager::Start(SOUND_BANK& Bank, FMOD::ChannelGroup* pGroup)
{
	if (Bank.Sounds.empty())
		return nullptr;

	/* 후보가 여럿이면 지난번과 다른 것 (같은 칼 소리가 연달아 나면 기계적으로 들림) */
	int32_t iIndex = 0;
	const int32_t iCount = static_cast<int32_t>(Bank.Sounds.size());
	if (iCount > 1)
	{
		iIndex = CGameInstance::Get().Random_Int(0, iCount - 2);
		if (iIndex >= Bank.iLastIndex && Bank.iLastIndex >= 0)
			++iIndex;
	}
	Bank.iLastIndex = iIndex;

	/* 멈춘 상태로 시작해서 볼륨·팬을 정한 뒤 재생 (첫 순간 큰 소리가 튀지 않게) */
	FMOD::Channel* pChannel = { nullptr };
	if (FMOD_OK != m_pSystem->playSound(Bank.Sounds[iIndex], pGroup, true, &pChannel))
		return nullptr;
	return pChannel;
}

void CSound_Manager::Play_Sound(const string& strTag, f32_t fVolume, f32_t fPan)
{
	shared_lock<shared_mutex> Lock(m_Mutex);
	SOUND_BANK* pBank = Find_Bank(strTag);
	if (!pBank || m_fClock - pBank->fLastStart < pBank->fMinGap)
		return;
	pBank->fLastStart = m_fClock;

	/* 동시 재생 상한: 끝난 채널은 빼고, 그래도 넘으면 가장 오래된 것을 끊는다 */
	auto Is_Playing = [](FMOD::Channel* pChannel) {
		bool isPlaying = false;
		return FMOD_OK == pChannel->isPlaying(&isPlaying) && isPlaying;	/* 끝나서 재사용된 채널은 INVALID_HANDLE */
	};
	pBank->Playing.erase(remove_if(pBank->Playing.begin(), pBank->Playing.end(), [&](FMOD::Channel* pChannel) { return !Is_Playing(pChannel); }), pBank->Playing.end());
	while (pBank->Playing.size() >= pBank->iMaxVoices)
	{
		pBank->Playing.front()->stop();
		pBank->Playing.pop_front();
	}

	FMOD::Channel* pChannel = Start(*pBank, m_pGroups[ETOUI(GROUP::SFX)]);
	if (!pChannel)
		return;
	pChannel->setVolume(pBank->fVolume * fVolume);
	pChannel->setPan(clamp(fPan, -1.f, 1.f));
	pChannel->setPaused(false);
	pBank->Playing.push_back(pChannel);
}

void CSound_Manager::Stop_Sound(const string& strTag)
{
	shared_lock<shared_mutex> Lock(m_Mutex);
	SOUND_BANK* pBank = Find_Bank(strTag);
	if (!pBank)
		return;
	for (FMOD::Channel* pChannel : pBank->Playing)
		pChannel->stop();
	pBank->Playing.clear();
}

void CSound_Manager::Play_BGM(const string& strTag, f32_t fFadeTime)
{
	/* 같은 곡이면 그대로 (마을 ↔ 세리아 방처럼 같은 곡이 이어지는 레벨) */
	if (strTag == m_strBGM && m_BGM.pChannel)
		return;

	Stop_BGM(fFadeTime);
	m_strBGM = strTag;

	shared_lock<shared_mutex> Lock(m_Mutex);
	SOUND_BANK* pBank = Find_Bank(strTag);
	if (!pBank)
		return;
	FMOD::Channel* pChannel = Start(*pBank, m_pGroups[ETOUI(GROUP::BGM)]);
	if (!pChannel)
		return;

	m_BGM.pChannel = pChannel;
	m_BGM.fBankVolume = pBank->fVolume;
	m_BGM.fVolume = fFadeTime > 0.f ? 0.f : 1.f;
	m_BGM.fTarget = 1.f;
	m_BGM.fSpeed = fFadeTime > 0.f ? 1.f / fFadeTime : FLT_MAX;
	pChannel->setVolume(m_BGM.fVolume * m_BGM.fBankVolume);
	pChannel->setPaused(false);
}

void CSound_Manager::Stop_BGM(f32_t fFadeTime)
{
	m_strBGM.clear();
	if (!m_BGM.pChannel)
		return;

	/* 줄어드는 목록으로 옮긴다 (새 곡과 겹쳐 들리며 바뀜) */
	m_BGM.fTarget = 0.f;
	m_BGM.fSpeed = fFadeTime > 0.f ? 1.f / fFadeTime : FLT_MAX;
	m_FadingBGM.push_back(m_BGM);
	m_BGM = BGM_TRACK{};
}

void CSound_Manager::Stop_All_Sounds()
{
	m_pGroups[ETOUI(GROUP::MASTER)]->stop();

	unique_lock<shared_mutex> Lock(m_Mutex);
	for (auto& Pair : m_Banks)
		Pair.second.Playing.clear();
	m_BGM = BGM_TRACK{};
	m_FadingBGM.clear();
	m_strBGM.clear();
}

void CSound_Manager::Set_Volume(GROUP eGroup, f32_t fVolume)
{
	m_fVolumes[ETOUI(eGroup)] = clamp(fVolume, 0.f, 1.f);
	m_pGroups[ETOUI(eGroup)]->setVolume(m_fVolumes[ETOUI(eGroup)]);
}

uint32_t CSound_Manager::Get_NumPlaying() const
{
	int32_t iCount = 0;
	m_pSystem->getChannelsPlaying(&iCount);
	return static_cast<uint32_t>(iCount);
}

void CSound_Manager::Update_Track(BGM_TRACK& Track, f32_t fTimeDelta)
{
	if (Track.fVolume < Track.fTarget)
		Track.fVolume = min(Track.fVolume + Track.fSpeed * fTimeDelta, Track.fTarget);
	else if (Track.fVolume > Track.fTarget)
		Track.fVolume = max(Track.fVolume - Track.fSpeed * fTimeDelta, Track.fTarget);
	Track.pChannel->setVolume(Track.fVolume * Track.fBankVolume);
}

void CSound_Manager::Update(f32_t fTimeDelta)
{
	m_fClock += fTimeDelta;

	if (m_BGM.pChannel)
		Update_Track(m_BGM, fTimeDelta);

	for (BGM_TRACK& Track : m_FadingBGM)
	{
		Update_Track(Track, fTimeDelta);
		if (Track.fVolume <= 0.f)
		{
			Track.pChannel->stop();
			Track.pChannel = nullptr;
		}
	}
	m_FadingBGM.erase(remove_if(m_FadingBGM.begin(), m_FadingBGM.end(), [](const BGM_TRACK& Track) { return nullptr == Track.pChannel; }), m_FadingBGM.end());

	m_pSystem->update();
}

unique_ptr<CSound_Manager> CSound_Manager::Create()
{
	auto pInstance = unique_ptr<CSound_Manager>(new CSound_Manager());

	if (FAILED(pInstance->Initialize()))
	{
		MSG_BOX("Failed to Create : CSound_Manager");
		return nullptr;
	}

	return pInstance;
}
