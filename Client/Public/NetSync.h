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
	} SNAPSHOT;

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
	} REMOTE_POSE;

	static constexpr f64_t SEND_INTERVAL = 0.05;		/* 초당 20번 */
	static constexpr f64_t INTERP_DELAY = 0.1;			/* 이만큼 과거를 그린다 */
	static constexpr f64_t SNAPSHOT_KEEP = 1.0;			/* 이보다 오래된 스냅숏은 버림 */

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
	void Send_LocalState(uint8_t iLevel, const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime);

	/* 그 사람의 INTERP_DELAY 전 위치 (두 스냅숏 사이 보간). 받은 게 없으면 false */
	bool_t Sample_Pose(uint16_t iID, REMOTE_POSE& Out) const;

	/* 동작을 시작한 순간 바로 보낸다 (전송 간격 제한 없음) */
	void Send_Action(uint8_t iLevel, const string& strAction, bool_t isCancel);

	/* 그 사람의 동작 시작 중 그릴 시각(지금 - INTERP_DELAY)이 된 것을 꺼낸다. 다른 레벨 것은 버림 */
	void Pop_DueActions(uint16_t iID, uint8_t iLevel, vector<ACTION_EVENT>& Out);

#ifdef USE_IMGUI
	void Render_ImGui();
#endif

private:
	void On_StateChanged(CNetClient::STATE eState);
	void Handle_Packet(const NET_PACKET& Packet);
	void On_State(const PKT_STATE& State);
	void On_Action(const PKT_ACTION& Action);
	f64_t Get_RenderTime(const MEMBER& Member) const { return Now() - Member.fClockOffset - INTERP_DELAY; }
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
	const chrono::steady_clock::time_point m_StartTime = chrono::steady_clock::now();
};

NS_END
