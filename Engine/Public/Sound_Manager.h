#pragma once

#include "Engine_Defines.h"

namespace FMOD
{
	class System;
	class Sound;
	class Channel;
	class ChannelGroup;
}

NS_BEGIN(Engine)

/* FMOD 2D 사운드 (다크소울 모작의 CSound_Manager를 2D 횡스크롤에 맞게 바꾼 것).
   - 사운드 "묶음" 하나 = 태그 + 파일 여러 개(재생할 때 랜덤 하나) + 볼륨 + 동시 재생 상한.
     같은 소리가 몬스터 25마리에게서 한꺼번에 나도 상한을 넘으면 가장 오래된 것을 끊는다 (소리가 뭉개지지 않게)
   - 3D 리스너 대신 좌우 팬: 월드 x가 화면 가운데에서 얼마나 벗어났나 (Play_Sound_At)
   - 배경음: 스트림으로 읽고, 곡을 바꾸면 이전 곡은 줄이고 새 곡은 키운다 (크로스페이드)
   - 그룹 볼륨: 전체 / 배경음 / 효과음
   - 로딩은 로더 스레드에서, 재생은 메인 스레드에서 → 묶음 목록만 shared_mutex로 잠근다 (FMOD Core API 자체는 기본 설정에서 스레드 안전) */
class CSound_Manager final
{
public:
	using GROUP = SOUND_GROUP;		/* 정의는 Engine_Enum.h */

private:
	CSound_Manager();

public:
	~CSound_Manager();

public:
	/* 파일 하나를 묶음에 더한다 (같은 태그로 여러 번 부르면 랜덤 후보가 늘어남) */
	HRESULT Load_Sound(const string& strTag, const string& strFilePath, bool_t isStream = false, f32_t fVolume = 1.f, uint32_t iMaxVoices = 4, f32_t fMinGap = 0.f);
	/* 사운드 표(JSON)를 통째로 읽는다: { "태그": { "files": [..], "volume": 1, "max": 4, "gap": 0, "stream": false }, ... }. 파일 경로는 strFolder 기준.
	   gap = 같은 태그를 이 시간(초) 안에 다시 부르면 무시 (여러 마리가 동시에 죽을 때 같은 소리가 몇 ms 차이로 겹쳐 울리는 것 방지) */
	HRESULT Load_SoundBank(const wstring_t& strJsonPath, const string& strFolder);
	bool_t Has_Sound(const string& strTag) const;

	/* fPan: -1 왼쪽 ~ 1 오른쪽 */
	void Play_Sound(const string& strTag, f32_t fVolume = 1.f, f32_t fPan = 0.f);
	void Stop_Sound(const string& strTag);
	void Play_BGM(const string& strTag, f32_t fFadeTime = 1.f);
	void Stop_BGM(f32_t fFadeTime = 1.f);
	const string& Get_BGM() const { return m_strBGM; }
	void Stop_All_Sounds();

	void Set_Volume(GROUP eGroup, f32_t fVolume);
	f32_t Get_Volume(GROUP eGroup) const { return m_fVolumes[ETOUI(eGroup)]; }
	uint32_t Get_NumPlaying() const;		/* 디버그: 지금 재생 중인 채널 수 */

	void Update(f32_t fTimeDelta);

private:
	typedef struct tagSoundBank
	{
		vector<FMOD::Sound*>	Sounds;			/* 랜덤 후보 */
		f32_t					fVolume = { 1.f };
		uint32_t				iMaxVoices = { 4 };
		bool_t					isStream = { false };
		deque<FMOD::Channel*>	Playing;		/* 재생 중 (오래된 것이 앞). 메인 스레드만 만진다 */
		int32_t					iLastIndex = { -1 };	/* 같은 후보가 연달아 나오지 않게 */
		f32_t					fMinGap = {};			/* 다시 낼 수 있는 최소 간격 (초) */
		f64_t					fLastStart = { -1e9 };	/* 마지막으로 시작한 시각 (m_fClock 기준) */
	} SOUND_BANK;

	/* 배경음 한 곡의 페이드 상태 */
	typedef struct tagBgmTrack
	{
		FMOD::Channel*	pChannel = { nullptr };
		f32_t			fVolume = {};			/* 지금 (0~1, 묶음 볼륨을 곱하기 전) */
		f32_t			fSpeed = { 1.f };		/* 초당 변화량 */
		f32_t			fTarget = {};
		f32_t			fBankVolume = { 1.f };
	} BGM_TRACK;

	FMOD::System*				m_pSystem = { nullptr };
	FMOD::ChannelGroup*			m_pGroups[ETOUI(GROUP::END)] = {};
	f32_t						m_fVolumes[ETOUI(GROUP::END)] = { 1.f, 1.f, 1.f };

	map<string, SOUND_BANK>		m_Banks;
	mutable shared_mutex		m_Mutex;		/* m_Banks의 넣기(로더 스레드) ↔ 찾기(메인 스레드) */

	f64_t						m_fClock = {};	/* Update가 쌓는 시간 (gap 비교용) */
	string						m_strBGM;
	BGM_TRACK					m_BGM;			/* 지금 곡 */
	vector<BGM_TRACK>			m_FadingBGM;	/* 줄어드는 이전 곡들 (0이 되면 멈춤) */

private:
	HRESULT Initialize();
	SOUND_BANK* Find_Bank(const string& strTag);
	FMOD::Channel* Start(SOUND_BANK& Bank, FMOD::ChannelGroup* pGroup);
	static void Update_Track(BGM_TRACK& Track, f32_t fTimeDelta);

public:
	static unique_ptr<CSound_Manager> Create();
};

NS_END
