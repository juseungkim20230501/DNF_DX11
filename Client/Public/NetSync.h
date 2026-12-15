#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"
#include "PacketAssembler.h"	/* NET_PACKET (받은 패킷을 읽는다) */
#include "Packet.h"
#include "FieldData.h"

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
		array<NET_BUFF, MAX_NET_BUFFS> Buffs = {};
	} SNAPSHOT;

	/* 받은 몬스터 상태 하나 (방장이 보낸 그 레벨 몬스터 전부) */
	typedef struct tagMonsterSnapshot
	{
		f64_t				fTime = 0.0;
		NET_PLACE			Place;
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
		NET_PLACE	Place;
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
		NET_PLACE	Place;
		string		strAction;
		bool_t		isCancel = false;
	} ACTION_EVENT;

	typedef struct tagMember
	{
		uint16_t		iID = 0;
		string			strJob;
		string			strName;					/* UTF-8 */
		NET_PLACE		Place;					/* 마지막으로 받은 STATE의 장소 (아직 없으면 레벨 0xFF) */
		int32_t			iHP = -1, iMaxHP = 0;	/* 마지막으로 받은 HP (-1 = 아직 모름). 장소가 달라도 갱신 → 파티원 HUD */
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
		array<NET_BUFF, MAX_NET_BUFFS> Buffs = {};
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

	/* 이름 (UTF-8). 나 = net.json "name" 또는 실행 인자 -name <이름>, 다른 사람 = 서버가 알려 준 이름 */
	const string& Get_MyName() const { return m_strName; }
	string Get_Name(uint16_t iID) const;

	/* ---- 파티 (서버가 정답을 가지고, 여기는 받은 것을 기억만 한다) ---- */
	typedef struct tagPartyNotice
	{
		enum class TYPE { INVITED, RESULT, JOINED, LEFT, LEADER, DISBANDED };
		TYPE			eType = TYPE::RESULT;
		uint16_t		iID = 0;				/* 관련된 사람 */
		PARTY_RESULT	eResult = PARTY_RESULT::DECLINED;
	} PARTY_NOTICE;

	bool_t Is_InParty() const { return m_iPartyID != 0; }
	uint16_t Get_PartyID() const { return m_iPartyID; }
	uint16_t Get_PartyLeaderID() const { return m_iPartyLeaderID; }
	const vector<uint16_t>& Get_PartyMembers() const { return m_PartyMembers; }		/* 나 포함, 들어온 순서 */
	bool_t Is_PartyLeader() const { return !Is_InParty() || m_iPartyLeaderID == m_iMyID; }	/* 혼자면 파티장 취급 (던전 입구가 반응) */
	bool_t Is_PartyMember(uint16_t iID) const { return find(m_PartyMembers.begin(), m_PartyMembers.end(), iID) != m_PartyMembers.end(); }

	void Invite_Party(uint16_t iTargetID);
	/* 받은 초대 (없으면 0) + 받은 지 지난 시간 */
	uint16_t Get_InviteFromID() const { return m_iInviteFromID; }
	f32_t Get_InviteElapsed() const { return static_cast<f32_t>(Now() - m_fInviteTime); }
	void Answer_Invite(bool_t isAccept);
	void Leave_Party();
	/* 화면에 띄울 알림 (UI가 꺼내 감) */
	void Pop_PartyNotices(vector<PARTY_NOTICE>& Out) { Out.insert(Out.end(), m_PartyNotices.begin(), m_PartyNotices.end()); m_PartyNotices.clear(); }

	/* 던전 입장: 파티장(또는 혼자)이 요청 → 서버가 파티원 전원에게 알림 → 모두 Pop_DungeonEnter로 받아서 이동.
	   오프라인이면 서버 없이 바로 나에게 */
	void Request_DungeonEnter(const string& strLevelFile);
	bool_t Pop_DungeonEnter(string& strLevelFile);

	/* ---- 장소 (레벨 + 인스턴스) ----
	   레벨이 시작할 때 Enter_Level로 알려 주면, 아래 보내기·받기 함수는 모두 "지금 장소" 기준으로 동작한다.
	   인스턴스 번호는 매번 계산한다 (재접속으로 내 ID가 바뀌거나 파티가 바뀌어도 바로 반영) */
	void Enter_Level(uint8_t iLevel, NET_INSTANCE eInstance);
	NET_PLACE Get_Place() const;
	bool_t Is_SamePlace(const MEMBER& Member) const { return Member.Place == Get_Place(); }
	/* 같은 던전(레벨·인스턴스)인가. 방은 달라도 됨 (게이트에서 파티원을 기다릴 때) */
	bool_t Is_SameInstance(const MEMBER& Member) const { return Member.Place.Is_SameInstance(Get_Place()); }

	/* ---- 던전 방 ----
	   방을 옮기면 장소가 바뀐다 → 이전 방 사람·몬스터 상태·HIT는 자동으로 무시된다.
	   방장이 "파티원 전원이 게이트에 왔다"고 판단하면 Send_RoomMove → 같은 방 사람들이 Pop_RoomMove로 받아 같이 옮긴다 */
	void Set_Room(uint8_t iRoom);
	uint8_t Get_Room() const { return m_iRoom; }
	void Send_RoomMove(uint8_t iNextRoom);
	bool_t Pop_RoomMove(uint8_t& iNextRoom);

	/* 레벨이 매 프레임 부른다. 접속 중이면 SEND_INTERVAL마다 STATE를 보낸다 */
	void Send_LocalState(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable, int32_t iHP, int32_t iMaxHP,
		const array<NET_BUFF, MAX_NET_BUFFS>& Buffs);

	/* 그 사람의 INTERP_DELAY 전 위치 (두 스냅숏 사이 보간). 받은 게 없으면 false */
	bool_t Sample_Pose(uint16_t iID, REMOTE_POSE& Out) const;

	/* 동작을 시작한 순간 바로 보낸다 (전송 간격 제한 없음) */
	void Send_Action(const string& strAction, bool_t isCancel);

	/* 그 사람의 동작 시작 중 그릴 시각(지금 - INTERP_DELAY)이 된 것을 꺼낸다. 다른 장소 것은 버림 */
	void Pop_DueActions(uint16_t iID, vector<ACTION_EVENT>& Out);

	/* ---- 몬스터 (5단계) ----
	   몬스터 방장 = 같은 장소에 가장 오래 있던 사람 (차이가 0.5초 안이면 번호가 작은 사람).
	   방장만 몬스터 AI·피격을 계산하고 결과를 보낸다. 나머지는 받은 대로 그리고, 자기가 때린 것은 HIT로 방장에게 알린다.
	   세리아 방처럼 나만 있는 장소는 후보가 나뿐이라 항상 내가 방장 */
	uint16_t Get_MonsterHostID() const;	/* 오프라인이면 0 */
	bool_t Is_MonsterHost() const { return !Is_Online() || Get_MonsterHostID() == m_iMyID; }

	/* 방장: 초당 20번 (같은 장소에 다른 사람이 있을 때만) */
	void Send_MonsterState(const vector<NET_MONSTER>& Monsters);
	/* 방장이 아닌 사람: 방장이 보낸 몬스터 상태를 0.1초 늦은 시점으로 보간. 받은 게 없으면 false */
	bool_t Sample_Monsters(uint16_t iHostID, vector<MONSTER_POSE>& Out) const;

	void Send_Hit(uint8_t iMonsterID, uint8_t iHit, bool_t isProjectile, f32_t fDir, const string& strAction);
	void Pop_Hits(vector<NET_HIT>& Out);	/* 받은 HIT 중 지금 장소 것 (다른 것은 버림) */

	/* 던전 결과: 클리어 순간 내 기록을 보내고, 같은 장소 사람들 것을 받는다 */
	typedef struct tagDungeonResult
	{
		uint16_t	iID = 0;
		f32_t		fTime = {};
		uint32_t	iDamage = 0;
		uint32_t	iHits = 0;
		uint32_t	iTaken = 0;
	} DUNGEON_RESULT;
	void Send_DungeonResult(const DUNGEON_RESULT& Result);
	void Pop_DungeonResults(vector<DUNGEON_RESULT>& Out);

#ifdef USE_IMGUI
	void Render_ImGui();
#endif

private:
	void On_StateChanged(NET_STATE eState);
	void Handle_Packet(const NET_PACKET& Packet);
	void On_State(const PKT_STATE& State);
	void On_Action(const PKT_ACTION& Action);
	void On_MonsterState(const NET_PACKET& Packet);
	void On_Hit(const PKT_HIT& Hit);
	void On_PartyUpdate(const PKT_S_PARTY_UPDATE& Update);
	void Add_Notice(PARTY_NOTICE::TYPE eType, uint16_t iID, PARTY_RESULT eResult = PARTY_RESULT::DECLINED);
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
	string				m_strName;				/* 비어 있으면 서버가 #번호로 */

	NET_STATE	m_ePrevState = NET_STATE::IDLE;
	uint16_t			m_iMyID = 0;
	vector<MEMBER>		m_Members;
	vector<NET_PACKET>	m_Received;				/* 프레임마다 재사용 (매번 새로 할당하지 않게) */
	deque<string>		m_Logs;					/* ImGui 표시용 최근 기록 */
	f64_t				m_fLastSendTime = -1.0;
	uint32_t			m_iNumSent = 0;
	f64_t				m_fLevelEnterTime = 0.0;
	uint8_t				m_iLevel = 0xFF;
	uint8_t				m_iRoom = 0;
	int32_t				m_iRoomMove = -1;		/* 받은 다음 방 (-1 = 없음) */
	NET_INSTANCE		m_eInstance = NET_INSTANCE::SHARED;
	uint16_t			m_iPartyID = 0;			/* 0 = 파티 없음 (서버가 S_PARTY_UPDATE로 알려 줌) */
	uint16_t			m_iPartyLeaderID = 0;
	vector<uint16_t>	m_PartyMembers;
	uint16_t			m_iInviteFromID = 0;
	f64_t				m_fInviteTime = 0.0;
	vector<PARTY_NOTICE> m_PartyNotices;
	string				m_strDungeonEnter;		/* 받은 던전 입장 (비어 있으면 없음) */
	f64_t				m_fLastConnectTime = 0.0;
	static constexpr f64_t RECONNECT_INTERVAL = 3.0;	/* 서버가 없거나 끊기면 이 간격으로 다시 접속 시도 */
	f64_t				m_fLastMonsterSendTime = -1.0;
	vector<NET_HIT>		m_PendingHits;
	vector<DUNGEON_RESULT> m_PendingResults;		/* 받은 다른 사람 결과 (지금 장소 것만) */
	const chrono::steady_clock::time_point m_StartTime = chrono::steady_clock::now();
};

NS_END
