#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"
#include "NetClient.h"
#include "Packet.h"

NS_BEGIN(Client)

/* 네트워크 접속과 파티 명단 (던파 규칙 쪽. 소켓·스레드는 Engine CNetClient가 함)

   레벨이 바뀌어도 접속은 유지되므로 레벨이 아니라 이 객체(프로그램 전체에 하나)가 가진다.
   메인 스레드에서만 쓴다: MainApp이 매 프레임 시작에 Update → 받은 패킷을 꺼내 처리

   2단계: 접속 → HELLO → WELCOME으로 내 ID·먼저 온 사람 받기, JOIN/LEAVE로 명단 갱신
   3단계: 내 위치를 초당 20번 보내고(Send_LocalState), 받은 위치는 사람마다 스냅숏으로 쌓아 두었다가
          레벨이 0.1초 늦은 시점의 위치를 두 스냅숏 사이에서 보간해 가져간다(Sample_Pose)

   왜 0.1초 늦게 그리나 (보간)
   - 위치는 0.05초마다 한 번씩만 온다. 받는 즉시 그 자리로 옮기면 1초에 20번 "툭툭" 순간이동해 보인다.
   - 일부러 조금 과거를 그리면 그 시점 앞뒤의 두 스냅숏을 항상 갖고 있으므로 그 사이를 부드럽게 채울 수 있다.
   - 0.1초 = 보내는 간격(0.05초)의 2배: 패킷 하나가 조금 늦게 와도 아직 다음 것을 기다릴 여유가 있다.
   - 대가: 상대가 0.1초 늦게 보인다. 판정은 각자 자기 화면 기준이라(공격한 클라가 판정) 게임에는 문제없다 */
class CNetSync final
{
	DECLARE_SINGLETON(CNetSync)

public:
	/* 받은 위치 하나 (보낸 쪽 시각 기준) */
	typedef struct tagSnapshot
	{
		f64_t		fTime = 0.0;		/* 보낸 쪽 시계(초) */
		float3_t	vPos = {};
		f32_t		fDir = 1.f;
		string		strClip;
		f32_t		fClipTime = 0.f;
		f32_t		fLevelTime = 0.f;	/* 보낸 순간 그 사람이 이 레벨에 있던 시간(초) → 몬스터 방장 정하기 */
		bool_t		isHittable = true;
	} SNAPSHOT;

	/* 받은 몬스터 상태 하나 (방장이 보낸 그 레벨 몬스터 전부) */
	typedef struct tagMonsterSnapshot
	{
		f64_t				fTime = 0.0;
		uint8_t				iLevel = 0;
		vector<NET_MONSTER>	Monsters;
	} MONSTER_SNAPSHOT;

	/* 레벨이 꼭두각시 몬스터에 적용할 값 (보간 결과) */
	typedef struct tagMonsterPose
	{
		uint8_t		iID = 0;
		float3_t	vPos = {};
		f32_t		fDir = 1.f;
		string		strClip;
		f32_t		fClipTime = 0.f;
		int32_t		iHP = 0;
		f32_t		fFreeze = 0.f;
		f32_t		fBlackout = 0.f;
		string		strFreezeEffect;
		bool_t		isHittable = true;
	} MONSTER_POSE;

	/* 받은 HIT (방장만 쓴다) */
	typedef struct tagNetHit
	{
		uint16_t	iSenderID = 0;
		uint8_t		iLevel = 0;
		uint8_t		iMonsterID = 0;
		uint8_t		iHit = 0;
		bool_t		isProjectile = false;
		f32_t		fDir = 1.f;
		string		strAction;
	} NET_HIT;

	/* 받은 동작 시작 하나 */
	typedef struct tagActionEvent
	{
		f64_t		fTime = 0.0;		/* 보낸 쪽 시계(초) */
		uint8_t		iLevel = 0;
		string		strAction;
		bool_t		isCancel = false;
	} ACTION_EVENT;

	typedef struct tagMember
	{
		uint16_t		iID = 0;
		string			strJob;
		uint8_t			iLevel = 0xFF;			/* 마지막으로 받은 STATE의 레벨 (아직 없으면 0xFF) */
		deque<SNAPSHOT>	Snapshots;				/* 시각 순서. 최근 약 1초만 남긴다 */
		deque<ACTION_EVENT> Actions;			/* 받았지만 아직 그릴 시각이 안 된 동작 시작 */
		deque<MONSTER_SNAPSHOT> MonsterSnapshots;	/* 이 사람이 방장일 때 보낸 몬스터 상태 */
		uint32_t		iNumMonsterStates = 0;
		f64_t			fClockOffset = 0.0;		/* 내 시계 - 상대 시계 (+ 전달 지연). 받은 것 중 가장 작은 값 */
		bool_t			hasClockOffset = false;
		uint32_t		iNumStates = 0;			/* 받은 STATE 수 (표시용) */
	} MEMBER;

	/* 레벨이 원격 캐릭터에 적용할 값 (보간 결과) */
	typedef struct tagRemotePose
	{
		float3_t	vPos = {};
		f32_t		fDir = 1.f;
		string		strClip;
		f32_t		fClipTime = 0.f;
		bool_t		isHittable = true;
	} REMOTE_POSE;

	static constexpr f64_t SEND_INTERVAL = 0.05;		/* 초당 20번 */
	static constexpr f64_t INTERP_DELAY = 0.1;			/* 이만큼 과거를 그린다 */
	static constexpr f64_t SNAPSHOT_KEEP = 1.0;			/* 이보다 오래된 스냅숏은 버림 */
	/* 몬스터 전송 횟수·보간 지연 (플레이어와 따로 조절할 수 있게 분리).
	   60번 · 0.05초도 시험해 봄 → 같은 PC에서는 반응이 빨라지지만 왕복 시간(인터넷 지연)은 못 줄이고 통신량이 3배.
	   그래서 20번 · 0.1초로 두고, 내가 때린 반응은 예측(CMonster::Predict_Hit)으로 바로 보여 준다 */
	static constexpr f64_t MONSTER_SEND_INTERVAL = 0.05;
	static constexpr f64_t MONSTER_INTERP_DELAY = 0.1;

public:
	CNetSync() = default;
	~CNetSync() = default;

public:
	/* Data/net.json을 읽고, auto_connect면 접속 시작 (바로 돌아옴. 서버가 없으면 몇 초 뒤 오프라인) */
	void Initialize();

	/* 매 프레임 시작 (게임 Update 전): 연결 상태 변화 확인, 받은 패킷 처리 */
	void Update();

	void Connect();
	void Disconnect();

	/* WELCOME을 받아 파티에 들어와 있나 */
	bool_t Is_Online() const { return m_iMyID != 0; }
	uint16_t Get_MyID() const { return m_iMyID; }
	const vector<MEMBER>& Get_Members() const { return m_Members; }		/* 나를 뺀 다른 사람들 */
	const MEMBER* Find_Member(uint16_t iID) const;

	/* 레벨이 매 프레임 부른다. 접속 중이면 SEND_INTERVAL마다 STATE를 보낸다 */
	void Send_LocalState(uint8_t iLevel, const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable);

	/* 그 사람의 INTERP_DELAY 전 위치 (두 스냅숏 사이 보간). 받은 게 없으면 false */
	bool_t Sample_Pose(uint16_t iID, REMOTE_POSE& Out) const;

	/* 동작을 시작한 순간 바로 보낸다 (전송 간격 제한 없음) */
	void Send_Action(uint8_t iLevel, const string& strAction, bool_t isCancel);

	/* 그 사람의 동작 시작 중 그릴 시각(지금 - INTERP_DELAY)이 된 것을 꺼낸다. 다른 레벨 것은 버림 */
	void Pop_DueActions(uint16_t iID, uint8_t iLevel, vector<ACTION_EVENT>& Out);

	/* ---- 몬스터 (5단계) ----
	   몬스터 방장 = 그 레벨에 가장 오래 있던 사람 (차이가 0.5초 안이면 번호가 작은 사람).
	   방장만 몬스터 AI·피격을 계산하고 결과를 보낸다. 나머지는 받은 대로 그리고, 자기가 때린 것은 HIT로 방장에게 알린다 */
	void Enter_Level(uint8_t iLevel);			/* 레벨이 시작할 때 (체류 시간 기준점) */
	uint16_t Get_MonsterHostID(uint8_t iLevel) const;	/* 오프라인이면 0 */
	bool_t Is_MonsterHost(uint8_t iLevel) const { return !Is_Online() || Get_MonsterHostID(iLevel) == m_iMyID; }

	/* 방장: 초당 20번 (같은 레벨에 다른 사람이 있을 때만) */
	void Send_MonsterState(uint8_t iLevel, const vector<NET_MONSTER>& Monsters);
	/* 방장이 아닌 사람: 방장이 보낸 몬스터 상태를 0.1초 늦은 시점으로 보간. 받은 게 없으면 false */
	bool_t Sample_Monsters(uint16_t iHostID, uint8_t iLevel, vector<MONSTER_POSE>& Out) const;

	void Send_Hit(uint8_t iLevel, uint8_t iMonsterID, uint8_t iHit, bool_t isProjectile, f32_t fDir, const string& strAction);
	void Pop_Hits(uint8_t iLevel, vector<NET_HIT>& Out);	/* 받은 HIT 중 그 레벨 것 (다른 것은 버림) */

#ifdef USE_IMGUI
	void Render_ImGui();
#endif

private:
	void On_StateChanged(CNetClient::STATE eState);
	void Handle_Packet(const NET_PACKET& Packet);
	void On_State(const PKT_STATE& State);
	void On_Action(const PKT_ACTION& Action);
	void On_MonsterState(const NET_PACKET& Packet);
	void On_Hit(const PKT_HIT& Hit);
	f64_t Get_RenderTime(const MEMBER& Member, f64_t fDelay = INTERP_DELAY) const { return Now() - Member.fClockOffset - fDelay; }
	MEMBER* Find_Member(uint16_t iID);
	f64_t Now() const;		/* 이 프로그램 시작부터 흐른 초 (steady_clock: 시스템 시간을 바꿔도 거꾸로 가지 않음) */
	void Reset_Party();
	void Add_Log(const char* pFormat, ...);

private:
	/* 설정 (net.json) */
	string				m_strIP = "127.0.0.1";
	uint16_t			m_iPort = DEFAULT_PORT;
	bool_t				m_isAutoConnect = true;
	string				m_strJob = "asura";		/* 직업이 하나뿐이라 고정. 직업 선택이 생기면 로컬 플레이어에서 받음 */

	CNetClient::STATE	m_ePrevState = CNetClient::STATE::IDLE;
	uint16_t			m_iMyID = 0;
	vector<MEMBER>		m_Members;
	vector<NET_PACKET>	m_Received;				/* 프레임마다 재사용 (매번 새로 할당하지 않게) */
	deque<string>		m_Logs;					/* ImGui 표시용 최근 기록 */
	f64_t				m_fLastSendTime = -1.0;
	uint32_t			m_iNumSent = 0;
	f64_t				m_fLevelEnterTime = 0.0;
	f64_t				m_fLastConnectTime = 0.0;
	static constexpr f64_t RECONNECT_INTERVAL = 3.0;	/* 서버가 없거나 끊기면 이 간격으로 다시 접속 시도 */
	f64_t				m_fLastMonsterSendTime = -1.0;
	vector<NET_HIT>		m_PendingHits;
	const chrono::steady_clock::time_point m_StartTime = chrono::steady_clock::now();
};

NS_END
