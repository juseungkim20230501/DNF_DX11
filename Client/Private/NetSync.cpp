#include "NetSync.h"
#include "GameInstance.h"
#include "FieldData.h"

#include <cstdarg>
#include <shellapi.h>		/* CommandLineToArgvW (실행 인자 -name) */
#pragma comment(lib, "Shell32.lib")

#include "JsonUtil.h"

#ifdef USE_IMGUI
#undef new
#include "imgui.h"
#ifdef _DEBUG
#define new DBG_NEW
#endif
#endif

void CNetSync::Initialize()
{
	/* {"auto_connect": true, "ip": "127.0.0.1", "port": 7777}. 파일이 없으면 기본값 */
	json_t Json;
	if (Json_Load(TEXT("../Resources/Data/net.json"), Json))
	{
		m_isAutoConnect = Json.value("auto_connect", m_isAutoConnect);
		m_strIP = Json.value("ip", m_strIP);
		m_iPort = Json.value("port", m_iPort);
		m_strName = Json.value("name", m_strName);
	}

	/* 실행 인자 -name <이름> 이 있으면 그걸 쓴다 (같은 PC에서 창 여러 개를 띄워 테스트할 때 이름을 다르게) */
	int iArgc = 0;
	if (LPWSTR* pArgv = CommandLineToArgvW(GetCommandLineW(), &iArgc))
	{
		for (int i = 1; i + 1 < iArgc; ++i)
		{
			if (0 != lstrcmpiW(pArgv[i], L"-name"))
				continue;
			m_strName = To_UTF8(pArgv[i + 1]);
		}
		LocalFree(pArgv);
	}

	/* 창 제목에 이름: 같은 PC에서 창을 여러 개 띄웠을 때 녹화 프로그램(OBS 창 캡처)이 제목으로 창을 구분한다.
	   Debug 빌드는 매 프레임 디버그 정보로 제목을 덮어씀 */
	if (!m_strName.empty())
		SetWindowTextW(g_hWnd, To_Wide("DNF - " + m_strName).c_str());

	if (m_isAutoConnect)
		Connect();
}

void CNetSync::Connect()
{
	m_fLastConnectTime = Now();
	Reset_Party();
	Add_Log("접속 시도 %s:%u", m_strIP.c_str(), m_iPort);
	CGameInstance::Get().Net_Connect(m_strIP, m_iPort);
}

void CNetSync::Disconnect()
{
	CGameInstance::Get().Net_Disconnect();
	if (Is_Online())
		Add_Log("접속 끊음");
	Reset_Party();
	m_ePrevState = NET_STATE::IDLE;
}

void CNetSync::Update()
{
	CGameInstance& GameInstance = CGameInstance::Get();

	/* 연결 상태는 수신 스레드가 바꾼다 → 매 프레임 지난 값과 비교해서 바뀐 순간만 처리 */
	const NET_STATE eState = GameInstance.Get_NetState();
	if (eState != m_ePrevState)
	{
		m_ePrevState = eState;
		On_StateChanged(eState);
	}

	/* 자동 재접속: 서버가 없었거나 끊겼으면 일정 간격으로 다시 시도 (서버를 나중에 켜거나 재시작해도 게임을 다시 켤 필요 없음).
	   직접 끊었거나(Disconnect 버튼) 서버가 거절했으면(버전·인원) IDLE이라 다시 시도하지 않는다 */
	const bool_t isLost = (NET_STATE::CONNECT_FAILED == eState || NET_STATE::DISCONNECTED == eState);
	if (m_isAutoConnect && isLost && Now() - m_fLastConnectTime >= RECONNECT_INTERVAL)
		Connect();

	m_Received.clear();
	GameInstance.Net_PopPackets(m_Received);
	for (auto& Packet : m_Received)
		Handle_Packet(Packet);
}

void CNetSync::On_StateChanged(NET_STATE eState)
{
	switch (eState)
	{
	case NET_STATE::CONNECTED:
	{
		/* 연결되면 바로 자기소개. 서버는 HELLO를 받기 전에는 이 연결의 게임 패킷을 무시한다 */
		Add_Log("연결됨 → HELLO 보냄");
		auto Hello = Make_Packet<PKT_C_HELLO>(PACKET_TYPE::C_HELLO);
		Copy_Name(Hello.szJob, sizeof(Hello.szJob), m_strJob.c_str());
		Copy_Name(Hello.szName, sizeof(Hello.szName), m_strName.c_str());
		CGameInstance::Get().Net_Send(&Hello, sizeof(Hello));
		break;
	}
	case NET_STATE::CONNECT_FAILED:
		Add_Log("서버 없음 → 오프라인으로 진행 (%.0f초마다 다시 시도)", RECONNECT_INTERVAL);
		break;
	case NET_STATE::DISCONNECTED:
		Add_Log("서버와 연결 끊김 → 오프라인");
		Reset_Party();
		break;
	default:
		break;
	}
}

void CNetSync::Handle_Packet(const NET_PACKET& Packet)
{
	switch (static_cast<PACKET_TYPE>(Packet.iType))
	{
	case PACKET_TYPE::S_WELCOME:
		if (const PKT_S_WELCOME* pWelcome = Packet.As<PKT_S_WELCOME>())
		{
			m_iMyID = pWelcome->iMyID;
			m_Members.clear();
			const uint32_t iNum = min<uint32_t>(pWelcome->iNumOthers, MAX_PLAYERS);
			for (uint32_t i = 0; i < iNum; ++i)
			{
				MEMBER Member;
				Member.iID = pWelcome->Others[i].iID;
				Member.strJob = Read_Name(pWelcome->Others[i].szJob, JOB_NAME_LEN);
				Member.strName = Read_Name(pWelcome->Others[i].szName, PLAYER_NAME_LEN);
				m_Members.push_back(std::move(Member));
			}
			Add_Log("참가 완료: 내 ID #%u, 먼저 온 사람 %u명", m_iMyID, iNum);
		}
		break;

	case PACKET_TYPE::S_REJECT:
		if (const PKT_S_REJECT* pReject = Packet.As<PKT_S_REJECT>())
		{
			Add_Log(pReject->eReason == REJECT_REASON::VERSION ? "거절됨: 버전이 다름" : "거절됨: 인원 초과");
			/* 서버는 알리기만 하고, 끊는 건 클라가 한다 */
			Disconnect();
		}
		break;

	case PACKET_TYPE::S_JOIN:
		if (const PKT_S_JOIN* pJoin = Packet.As<PKT_S_JOIN>())
		{
			MEMBER Member;
			Member.iID = pJoin->Member.iID;
			Member.strJob = Read_Name(pJoin->Member.szJob, JOB_NAME_LEN);
			Member.strName = Read_Name(pJoin->Member.szName, PLAYER_NAME_LEN);
			Add_Log("#%u %s(%s) 들어옴", Member.iID, Member.strName.c_str(), Member.strJob.c_str());
			m_Members.push_back(std::move(Member));
		}
		break;

	case PACKET_TYPE::S_LEAVE:
		if (const PKT_S_LEAVE* pLeave = Packet.As<PKT_S_LEAVE>())
		{
			const uint16_t iID = pLeave->iID;
			m_Members.erase(remove_if(m_Members.begin(), m_Members.end(), [iID](const MEMBER& Member) { return Member.iID == iID; }), m_Members.end());
			if (m_iInviteFromID == iID)
				m_iInviteFromID = 0;		/* 초대한 사람이 나감 → 초대 창 닫기 */
			Add_Log("#%u 나감", iID);
		}
		break;

	case PACKET_TYPE::STATE:
		if (const PKT_STATE* pState = Packet.As<PKT_STATE>())
			On_State(*pState);
		break;

	case PACKET_TYPE::ACTION:
		if (const PKT_ACTION* pAction = Packet.As<PKT_ACTION>())
			On_Action(*pAction);
		break;

	case PACKET_TYPE::MONSTER_STATE:
		On_MonsterState(Packet);		/* 가변 길이라 As<T>를 못 씀 → 안에서 크기 검사 */
		break;

	case PACKET_TYPE::DUNGEON_RESULT:
		if (const PKT_DUNGEON_RESULT* pResult = Packet.As<PKT_DUNGEON_RESULT>())
		{
			/* 같은 던전(같은 파티 인스턴스) 사람 것만. 결과창이 아직 안 열렸으면 쌓아 둔다 (레벨이 바뀌면 비움) */
			if (pResult->Place == Get_Place())
			{
				DUNGEON_RESULT Result;
				Result.iID = pResult->Relay.iSenderID;
				Result.fTime = pResult->iTimeMs / 1000.f;
				Result.iDamage = pResult->iDamage;
				Result.iHits = pResult->iHits;
				Result.iTaken = pResult->iTaken;
				m_PendingResults.push_back(Result);
			}
		}
		break;

	case PACKET_TYPE::ROOM_MOVE:
		if (const PKT_ROOM_MOVE* pMove = Packet.As<PKT_ROOM_MOVE>())
		{
			/* 지금 내가 있는 방에서 보낸 것만 (이미 옮겼거나 다른 던전이면 무시).
			   보내는 사람은 방장이지만 받는 쪽에서 방장인지 다시 따지지 않는다: 방장이 막 바뀌는 순간 판단이 엇갈리면 나만 남겨질 수 있어서 */
			if (pMove->Place == Get_Place())
			{
				m_iRoomMove = pMove->iNextRoom;
				Add_Log("#%u: 다음 방 %u", pMove->Relay.iSenderID, pMove->iNextRoom);
			}
		}
		break;

	case PACKET_TYPE::HIT:
		if (const PKT_HIT* pHit = Packet.As<PKT_HIT>())
			On_Hit(*pHit);
		break;

	case PACKET_TYPE::S_PARTY_INVITED:
		if (const PKT_S_PARTY_INVITED* pInvited = Packet.As<PKT_S_PARTY_INVITED>())
		{
			m_iInviteFromID = pInvited->iFromID;
			m_fInviteTime = Now();
			Add_Notice(PARTY_NOTICE::TYPE::INVITED, pInvited->iFromID);
			Add_Log("%s님이 파티에 초대함", Get_Name(pInvited->iFromID).c_str());
		}
		break;

	case PACKET_TYPE::S_PARTY_RESULT:
		if (const PKT_S_PARTY_RESULT* pResult = Packet.As<PKT_S_PARTY_RESULT>())
		{
			Add_Notice(PARTY_NOTICE::TYPE::RESULT, pResult->iTargetID, pResult->eResult);
			Add_Log("초대 안 됨: %s (이유 %u)", Get_Name(pResult->iTargetID).c_str(), ETOUI(pResult->eResult));
		}
		break;

	case PACKET_TYPE::S_PARTY_UPDATE:
		if (const PKT_S_PARTY_UPDATE* pUpdate = Packet.As<PKT_S_PARTY_UPDATE>())
			On_PartyUpdate(*pUpdate);
		break;

	case PACKET_TYPE::S_DUNGEON_ENTER:
		if (const PKT_S_DUNGEON_ENTER* pEnter = Packet.As<PKT_S_DUNGEON_ENTER>())
		{
			m_strDungeonEnter = Read_Name(pEnter->szLevelFile, sizeof(pEnter->szLevelFile));
			Add_Log("던전 입장: %s (파티 %u)", m_strDungeonEnter.c_str(), pEnter->iPartyID);
		}
		break;

	default:
		break;		/* 모르는 종류(새 버전 패킷 등)는 버린다 */
	}
}

void CNetSync::On_State(const PKT_STATE& State)
{
	/* 명단에 없는 사람(JOIN보다 먼저 온 패킷 등)은 버린다. 위치는 초당 20번 오니 하나 버려도 곧 다음 것이 온다 */
	MEMBER* pMember = Find_Member(State.Relay.iSenderID);
	if (!pMember)
		return;

	SNAPSHOT Snapshot;
	Snapshot.fTime = State.iTimeMs / 1000.0;
	Snapshot.vPos = float3_t(State.fX, State.fY, State.fZ);
	Snapshot.fDir = State.iDir < 0 ? -1.f : 1.f;
	Snapshot.strClip = Read_Name(State.szClip, sizeof(State.szClip));
	Snapshot.fClipTime = State.fClipTime;
	Snapshot.fLevelTime = State.iLevelTimeMs / 1000.f;
	Snapshot.isHittable = (State.iFlags & STATE_FLAG_HITTABLE) != 0;
	copy(begin(State.Buffs), end(State.Buffs), Snapshot.Buffs.begin());
	pMember->iHP = State.iHP;
	pMember->iMaxHP = State.iMaxHP;

	/* 시계 차이: (내가 받은 시각 - 상대가 보낸 시각)은 "두 시계의 차 + 전달 지연"이다.
	   지연은 항상 0 이상이므로 지금까지 중 가장 작은 값이 실제 시계 차에 가장 가깝다 */
	const f64_t fOffset = Now() - Snapshot.fTime;
	if (!pMember->hasClockOffset || fOffset < pMember->fClockOffset)
	{
		pMember->fClockOffset = fOffset;
		pMember->hasClockOffset = true;
	}

	/* 장소가 바뀌면 이전 장소 스냅숏과 보간하지 않도록 비운다 (다른 맵 좌표끼리 섞이면 미끄러져 보임) */
	if (pMember->Place != State.Place)
	{
		pMember->Snapshots.clear();
		pMember->Actions.clear();
		pMember->MonsterSnapshots.clear();
	}
	pMember->Place = State.Place;

	/* TCP라 순서는 지켜진다. 그래도 시각이 거꾸로면(상대가 재시작 등) 버린다 */
	if (!pMember->Snapshots.empty() && Snapshot.fTime <= pMember->Snapshots.back().fTime)
		return;

	pMember->Snapshots.push_back(std::move(Snapshot));
	++pMember->iNumStates;

	while (pMember->Snapshots.size() > 2 && pMember->Snapshots.front().fTime < pMember->Snapshots.back().fTime - SNAPSHOT_KEEP)
		pMember->Snapshots.pop_front();
}

void CNetSync::On_Action(const PKT_ACTION& Action)
{
	MEMBER* pMember = Find_Member(Action.Relay.iSenderID);
	if (!pMember)
		return;

	ACTION_EVENT Event;
	Event.fTime = Action.iTimeMs / 1000.0;
	Event.Place = Action.Place;
	Event.strAction = Read_Name(Action.szAction, sizeof(Action.szAction));
	Event.isCancel = (Action.iFlags & ACTION_FLAG_CANCEL) != 0;
	pMember->Actions.push_back(std::move(Event));

	/* 캐릭터가 없어서(다른 레벨 등) 아무도 안 꺼내 가면 쌓이기만 하므로 개수를 제한 */
	while (pMember->Actions.size() > 32)
		pMember->Actions.pop_front();
}

void CNetSync::Send_Action(const string& strAction, bool_t isCancel)
{
	if (!Is_Online() || m_Members.empty())
		return;

	auto Action = Make_Packet<PKT_ACTION>(PACKET_TYPE::ACTION);
	Action.iTimeMs = static_cast<uint32_t>(Now() * 1000.0);
	Action.Place = Get_Place();
	Action.iFlags = isCancel ? ACTION_FLAG_CANCEL : 0;
	Copy_Name(Action.szAction, sizeof(Action.szAction), strAction.c_str());

	if (CGameInstance::Get().Net_Send(&Action, sizeof(Action)))
		++m_iNumSent;
}

void CNetSync::Pop_DueActions(uint16_t iID, vector<ACTION_EVENT>& Out)
{
	MEMBER* pMember = Find_Member(iID);
	if (!pMember || !pMember->hasClockOffset)
		return;		/* 시계 차를 아직 모름 (STATE를 하나도 못 받음) → 받을 때까지 보관 */

	/* 위치와 같은 시점(0.1초 전)에 꺼낸다 → 몸 애니메이션과 이펙트가 같은 순간에 시작 */
	const f64_t fRenderTime = Get_RenderTime(*pMember);
	const NET_PLACE Place = Get_Place();
	while (!pMember->Actions.empty() && pMember->Actions.front().fTime <= fRenderTime)
	{
		if (pMember->Actions.front().Place == Place)
			Out.push_back(std::move(pMember->Actions.front()));
		pMember->Actions.pop_front();
	}
}

void CNetSync::On_PartyUpdate(const PKT_S_PARTY_UPDATE& Update)
{
	const vector<uint16_t> Before = m_PartyMembers;
	const uint16_t iBeforeLeader = m_iPartyLeaderID;
	const bool_t wasInParty = Is_InParty();

	m_iPartyID = Update.iPartyID;
	m_iPartyLeaderID = Update.iLeaderID;
	m_PartyMembers.assign(Update.Members, Update.Members + min<uint32_t>(Update.iCount, MAX_PARTY));
	if (0 == m_iPartyID)
	{
		m_iPartyLeaderID = 0;
		m_PartyMembers.clear();
	}

	/* 무엇이 바뀌었나 → 알림 (UI 문구용) */
	if (wasInParty && !Is_InParty())
		Add_Notice(PARTY_NOTICE::TYPE::DISBANDED, 0);
	for (uint16_t iID : m_PartyMembers)
		if (iID != m_iMyID && find(Before.begin(), Before.end(), iID) == Before.end())
			Add_Notice(PARTY_NOTICE::TYPE::JOINED, iID);
	for (uint16_t iID : Before)
		if (iID != m_iMyID && Is_InParty() && !Is_PartyMember(iID))
			Add_Notice(PARTY_NOTICE::TYPE::LEFT, iID);
	if (wasInParty && Is_InParty() && iBeforeLeader != m_iPartyLeaderID)
		Add_Notice(PARTY_NOTICE::TYPE::LEADER, m_iPartyLeaderID);

	Add_Log("파티 %u: 파티장 #%u, %zu명", m_iPartyID, m_iPartyLeaderID, m_PartyMembers.size());
}

void CNetSync::Add_Notice(PARTY_NOTICE::TYPE eType, uint16_t iID, PARTY_RESULT eResult)
{
	PARTY_NOTICE Notice;
	Notice.eType = eType;
	Notice.iID = iID;
	Notice.eResult = eResult;
	m_PartyNotices.push_back(Notice);
	if (m_PartyNotices.size() > 16)		/* 아무도 안 꺼내 가도 쌓이지 않게 */
		m_PartyNotices.erase(m_PartyNotices.begin());
}

string CNetSync::Get_Name(uint16_t iID) const
{
	if (iID == m_iMyID)
		return m_strName.empty() ? "#" + to_string(iID) : m_strName;
	const MEMBER* pMember = Find_Member(iID);
	if (pMember && !pMember->strName.empty())
		return pMember->strName;
	return "#" + to_string(iID);
}

void CNetSync::Invite_Party(uint16_t iTargetID)
{
	if (!Is_Online())
		return;
	auto Invite = Make_Packet<PKT_C_PARTY_INVITE>(PACKET_TYPE::C_PARTY_INVITE);
	Invite.iTargetID = iTargetID;
	CGameInstance::Get().Net_Send(&Invite, sizeof(Invite));
	Add_Log("%s 초대 보냄", Get_Name(iTargetID).c_str());
}

void CNetSync::Answer_Invite(bool_t isAccept)
{
	if (!Is_Online() || 0 == m_iInviteFromID)
		return;
	auto Answer = Make_Packet<PKT_C_PARTY_ANSWER>(PACKET_TYPE::C_PARTY_ANSWER);
	Answer.iFromID = m_iInviteFromID;
	Answer.isAccept = isAccept ? 1 : 0;
	CGameInstance::Get().Net_Send(&Answer, sizeof(Answer));
	Add_Log("%s의 초대 %s", Get_Name(m_iInviteFromID).c_str(), isAccept ? "수락" : "거절");
	m_iInviteFromID = 0;
}

void CNetSync::Leave_Party()
{
	if (!Is_Online() || !Is_InParty())
		return;
	auto Leave = Make_Packet<PKT_C_PARTY_LEAVE>(PACKET_TYPE::C_PARTY_LEAVE);
	CGameInstance::Get().Net_Send(&Leave, sizeof(Leave));
}

void CNetSync::Request_DungeonEnter(const string& strLevelFile)
{
	if (!Is_Online())
	{
		m_strDungeonEnter = strLevelFile;		/* 서버가 없으면 바로 나 혼자 */
		return;
	}
	if (!Is_PartyLeader())
		return;
	auto Enter = Make_Packet<PKT_C_DUNGEON_ENTER>(PACKET_TYPE::C_DUNGEON_ENTER);
	Copy_Name(Enter.szLevelFile, sizeof(Enter.szLevelFile), strLevelFile.c_str());
	CGameInstance::Get().Net_Send(&Enter, sizeof(Enter));
}

bool_t CNetSync::Pop_DungeonEnter(string& strLevelFile)
{
	if (m_strDungeonEnter.empty())
		return false;
	strLevelFile = std::move(m_strDungeonEnter);
	m_strDungeonEnter.clear();
	return true;
}

void CNetSync::Enter_Level(uint8_t iLevel, NET_INSTANCE eInstance)
{
	m_iLevel = iLevel;
	m_iRoom = 0;
	m_iRoomMove = -1;
	m_eInstance = eInstance;
	m_fLevelEnterTime = Now();
	m_fLastMonsterSendTime = -1.0;
	m_PendingHits.clear();
	m_PendingResults.clear();
}

void CNetSync::Set_Room(uint8_t iRoom)
{
	/* 레벨 체류 시간(방장 정하기)은 그대로: 방을 옮겨도 같은 던전 */
	m_iRoom = iRoom;
	m_iRoomMove = -1;
	m_fLastMonsterSendTime = -1.0;
	m_PendingHits.clear();
}

void CNetSync::Send_RoomMove(uint8_t iNextRoom)
{
	if (!Is_Online())
		return;

	auto Packet = Make_Packet<PKT_ROOM_MOVE>(PACKET_TYPE::ROOM_MOVE);
	Packet.Place = Get_Place();
	Packet.iNextRoom = iNextRoom;
	if (CGameInstance::Get().Net_Send(&Packet, sizeof(Packet)))
		++m_iNumSent;
}

bool_t CNetSync::Pop_RoomMove(uint8_t& iNextRoom)
{
	if (m_iRoomMove < 0)
		return false;
	iNextRoom = static_cast<uint8_t>(m_iRoomMove);
	m_iRoomMove = -1;
	return true;
}

void CNetSync::Send_DungeonResult(const DUNGEON_RESULT& Result)
{
	if (!Is_Online())
		return;

	auto Packet = Make_Packet<PKT_DUNGEON_RESULT>(PACKET_TYPE::DUNGEON_RESULT);
	Packet.Place = Get_Place();
	Packet.iTimeMs = static_cast<uint32_t>(Result.fTime * 1000.f);
	Packet.iDamage = Result.iDamage;
	Packet.iHits = static_cast<uint16_t>(min(Result.iHits, 0xFFFFu));
	Packet.iTaken = Result.iTaken;
	CGameInstance::Get().Net_Send(&Packet, sizeof(Packet));
}

void CNetSync::Pop_DungeonResults(vector<DUNGEON_RESULT>& Out)
{
	Out.insert(Out.end(), m_PendingResults.begin(), m_PendingResults.end());
	m_PendingResults.clear();
}

NET_PLACE CNetSync::Get_Place() const
{
	NET_PLACE Place;
	Place.iLevel = m_iLevel;
	Place.iRoom = m_iRoom;
	switch (m_eInstance)
	{
	case NET_INSTANCE::SHARED:	Place.iInstance = 0; break;
	case NET_INSTANCE::PRIVATE:	Place.iInstance = m_iMyID; break;
	case NET_INSTANCE::PARTY:	Place.iInstance = m_iPartyID ? static_cast<uint16_t>(PARTY_INSTANCE_BASE + m_iPartyID) : m_iMyID; break;
	}
	return Place;
}

uint16_t CNetSync::Get_MonsterHostID() const
{
	if (!Is_Online())
		return 0;

	/* 후보 = 나 + 같은 장소에 있는 사람. 각자 "이 레벨에 있던 시간"이 가장 긴 사람이 방장.
	   상대 시간 = 마지막 STATE에 적힌 값 + 그 뒤로 흐른 시간. 위치가 1초 넘게 안 온 사람(로딩 중·끊김 직전)은 빼서 방장이 멈춰 있지 않게 */
	/* 파티 던전: 파티장이 같은 장소에 있으면 파티장 (동시 입장이라 "가장 오래 있던 사람"이 애매하므로).
	   파티장이 아직 로딩 중이거나 다른 곳이면 아래 기존 규칙 */
	if (NET_INSTANCE::PARTY == m_eInstance && Is_InParty())
	{
		if (m_iPartyLeaderID == m_iMyID)
			return m_iMyID;
		const MEMBER* pLeader = Find_Member(m_iPartyLeaderID);
		if (pLeader && Is_SamePlace(*pLeader) && !pLeader->Snapshots.empty() && pLeader->hasClockOffset
			&& (Now() - pLeader->fClockOffset) - pLeader->Snapshots.back().fTime <= 1.0)
			return m_iPartyLeaderID;
	}

	uint16_t iBestID = m_iMyID;
	f64_t fBestTime = Now() - m_fLevelEnterTime;

	for (const auto& Member : m_Members)
	{
		if (!Is_SamePlace(Member) || Member.Snapshots.empty() || !Member.hasClockOffset)
			continue;

		const SNAPSHOT& Last = Member.Snapshots.back();
		const f64_t fSince = (Now() - Member.fClockOffset) - Last.fTime;
		if (fSince > 1.0)
			continue;

		/* 거의 동시에 들어왔으면(0.5초 안) 번호가 작은 쪽. 양쪽 클라가 같은 결론을 내야 하므로 차이가 애매한 경우를 규칙으로 정한다 */
		const f64_t fTime = Last.fLevelTime + fSince;
		const bool_t isBetter = (fTime > fBestTime + 0.5) || (abs(fTime - fBestTime) <= 0.5 && Member.iID < iBestID);
		if (isBetter)
		{
			iBestID = Member.iID;
			fBestTime = fTime;
		}
	}
	return iBestID;
}

void CNetSync::Send_MonsterState(const vector<NET_MONSTER>& Monsters)
{
	if (!Is_Online())
		return;
	if (none_of(m_Members.begin(), m_Members.end(), [this](const MEMBER& Member) { return Is_SamePlace(Member); }))
		return;		/* 같은 장소에 받을 사람이 없음 */

	const f64_t fNow = Now();
	if (m_fLastMonsterSendTime >= 0.0 && fNow < m_fLastMonsterSendTime + MONSTER_SEND_INTERVAL)
		return;
	m_fLastMonsterSendTime = (m_fLastMonsterSendTime < 0.0 || fNow - m_fLastMonsterSendTime > MONSTER_SEND_INTERVAL * 3.0)
		? fNow : m_fLastMonsterSendTime + MONSTER_SEND_INTERVAL;

	/* 머리 + 몬스터 수만큼. 몬스터가 0마리여도 보낸다 (= "다 죽었다"를 알림) */
	const uint32_t iCount = min(static_cast<uint32_t>(Monsters.size()), MAX_NET_MONSTERS);
	const size_t iSize = sizeof(PKT_MONSTER_STATE) + iCount * sizeof(NET_MONSTER);

	PKT_MONSTER_STATE Head = Make_Packet<PKT_MONSTER_STATE>(PACKET_TYPE::MONSTER_STATE);
	Head.Relay.Header.iSize = static_cast<uint16_t>(iSize);
	Head.iTimeMs = static_cast<uint32_t>(fNow * 1000.0);
	Head.Place = Get_Place();
	Head.iCount = static_cast<uint8_t>(iCount);

	vector<char> Bytes(iSize);
	memcpy(Bytes.data(), &Head, sizeof(Head));
	if (iCount > 0)
		memcpy(Bytes.data() + sizeof(Head), Monsters.data(), iCount * sizeof(NET_MONSTER));

	if (CGameInstance::Get().Net_Send(Bytes.data(), static_cast<uint32_t>(iSize)))
		++m_iNumSent;
}

void CNetSync::On_MonsterState(const NET_PACKET& Packet)
{
	/* 가변 길이: 머리를 먼저 읽고, 실제 크기가 머리 + iCount × 64와 같은지 확인한 뒤에 몬스터를 읽는다
	   (크기를 믿지 않고 검사 → 잘못된 패킷이 와도 버퍼 밖을 읽지 않음) */
	if (Packet.Bytes.size() < sizeof(PKT_MONSTER_STATE))
		return;
	PKT_MONSTER_STATE Head;
	memcpy(&Head, Packet.Bytes.data(), sizeof(Head));
	if (Head.iCount > MAX_NET_MONSTERS || Packet.Bytes.size() != sizeof(Head) + Head.iCount * sizeof(NET_MONSTER))
		return;

	MEMBER* pMember = Find_Member(Head.Relay.iSenderID);
	if (!pMember)
		return;

	MONSTER_SNAPSHOT Snapshot;
	Snapshot.fTime = Head.iTimeMs / 1000.0;
	Snapshot.Place = Head.Place;
	Snapshot.Monsters.resize(Head.iCount);
	if (Head.iCount > 0)
		memcpy(Snapshot.Monsters.data(), Packet.Bytes.data() + sizeof(Head), Head.iCount * sizeof(NET_MONSTER));

	deque<MONSTER_SNAPSHOT>& Snaps = pMember->MonsterSnapshots;
	if (!Snaps.empty() && (Snaps.back().Place != Snapshot.Place || Snapshot.fTime <= Snaps.back().fTime))
		Snaps.clear();
	Snaps.push_back(std::move(Snapshot));
	++pMember->iNumMonsterStates;

	while (Snaps.size() > 2 && Snaps.front().fTime < Snaps.back().fTime - SNAPSHOT_KEEP)
		Snaps.pop_front();
}

bool_t CNetSync::Sample_Monsters(uint16_t iHostID, vector<MONSTER_POSE>& Out) const
{
	Out.clear();
	const MEMBER* pMember = Find_Member(iHostID);
	if (!pMember || !pMember->hasClockOffset || pMember->MonsterSnapshots.empty() || pMember->MonsterSnapshots.back().Place != Get_Place())
		return false;

	/* 플레이어와 같은 방식: 0.1초 늦은 시점을 사이에 둔 두 상태 A, B 사이를 채운다 */
	const deque<MONSTER_SNAPSHOT>& Snaps = pMember->MonsterSnapshots;
	const f64_t fRenderTime = Get_RenderTime(*pMember, MONSTER_INTERP_DELAY);
	size_t i = 0;
	while (i + 1 < Snaps.size() && Snaps[i + 1].fTime <= fRenderTime)
		++i;

	const MONSTER_SNAPSHOT& A = Snaps[i];
	const MONSTER_SNAPSHOT* pB = (i + 1 < Snaps.size() && fRenderTime > A.fTime) ? &Snaps[i + 1] : nullptr;
	const f32_t t = pB ? static_cast<f32_t>((fRenderTime - A.fTime) / (pB->fTime - A.fTime)) : 0.f;
	const f32_t fElapsed = static_cast<f32_t>(min(max(fRenderTime - A.fTime, 0.0), 0.25));

	/* 목록 = A의 몬스터 (A에 없는 번호는 그 시점에 이미 사라진 것) */
	for (const NET_MONSTER& M : A.Monsters)
	{
		MONSTER_POSE Pose;
		Pose.iID = M.iID;
		Pose.vPos = float3_t(M.fX, M.fY, M.fZ);
		Pose.fDir = M.iDir < 0 ? -1.f : 1.f;
		Pose.strClip = Read_Name(M.szClip, sizeof(M.szClip));
		Pose.fClipTime = M.fClipTime + fElapsed;
		Pose.iHP = M.iHP;
		Pose.fFreeze = M.fFreeze;
		Pose.fBlackout = max(0.f, M.fBlackout - fElapsed);
		Pose.strFreezeEffect = Read_Name(M.szFreezeEffect, sizeof(M.szFreezeEffect));
		Pose.isHittable = (M.iFlags & MONSTER_FLAG_HITTABLE) != 0;

		if (pB)
		{
			auto iter = find_if(pB->Monsters.begin(), pB->Monsters.end(), [&M](const NET_MONSTER& N) { return N.iID == M.iID; });
			if (iter != pB->Monsters.end())
			{
				XMStoreFloat3(&Pose.vPos, XMVectorLerp(XMLoadFloat3(&Pose.vPos), XMVectorSet(iter->fX, iter->fY, iter->fZ, 0.f), t));
				/* 같은 클립이면 B의 시간을 넘지 않게 (히트스톱·빙결로 멈춘 경우) */
				if (0 == strncmp(iter->szClip, M.szClip, MONSTER_CLIP_LEN) && iter->fClipTime >= M.fClipTime)
					Pose.fClipTime = min(Pose.fClipTime, iter->fClipTime);
			}
		}
		Out.push_back(std::move(Pose));
	}
	return true;
}

void CNetSync::Send_Hit(uint8_t iMonsterID, uint8_t iHit, bool_t isProjectile, f32_t fDir, const string& strAction)
{
	if (!Is_Online())
		return;

	auto Hit = Make_Packet<PKT_HIT>(PACKET_TYPE::HIT);
	Hit.Place = Get_Place();
	Hit.iMonsterID = iMonsterID;
	Hit.iHit = iHit;
	Hit.iFlags = isProjectile ? HIT_FLAG_PROJECTILE : 0;
	Hit.iDir = fDir < 0.f ? -1 : 1;
	Copy_Name(Hit.szAction, sizeof(Hit.szAction), strAction.c_str());

	if (CGameInstance::Get().Net_Send(&Hit, sizeof(Hit)))
		++m_iNumSent;
}

void CNetSync::On_Hit(const PKT_HIT& Hit)
{
	/* 방장이 아니어도 일단 받아 둔다 (레벨이 방장일 때만 꺼내 쓰고, 아니면 다음 레벨 시작 때 비워짐). 너무 쌓이지 않게 제한 */
	if (m_PendingHits.size() >= 256)
		return;

	NET_HIT Net;
	Net.iSenderID = Hit.Relay.iSenderID;
	Net.Place = Hit.Place;
	Net.iMonsterID = Hit.iMonsterID;
	Net.iHit = Hit.iHit;
	Net.isProjectile = (Hit.iFlags & HIT_FLAG_PROJECTILE) != 0;
	Net.fDir = Hit.iDir < 0 ? -1.f : 1.f;
	Net.strAction = Read_Name(Hit.szAction, sizeof(Hit.szAction));
	m_PendingHits.push_back(std::move(Net));
}

void CNetSync::Pop_Hits(vector<NET_HIT>& Out)
{
	const NET_PLACE Place = Get_Place();
	for (auto& Hit : m_PendingHits)
		if (Hit.Place == Place)
			Out.push_back(std::move(Hit));
	m_PendingHits.clear();
}

void CNetSync::Send_LocalState(const float3_t& vPos, f32_t fDir, const string& strClip, f32_t fClipTime, bool_t isHittable, int32_t iHP, int32_t iMaxHP,
	const array<NET_BUFF, MAX_NET_BUFFS>& Buffs)
{
	/* 받을 사람이 없으면 보내지 않는다 (누가 들어오면 JOIN을 받은 다음 프레임부터 보냄) */
	if (!Is_Online() || m_Members.empty())
		return;

	/* 다음 보낼 시각을 정확히 0.05초씩 미룬다.
	   "지난번 보낸 지 0.05초 지났나"로 재면 60fps(한 프레임 0.0167초)에서 0.05에 살짝 못 미친 프레임을 건너뛰어
	   4프레임(0.067초)마다 보내는 경우가 생겨 초당 17~18번이 된다 */
	const f64_t fNow = Now();
	if (m_fLastSendTime >= 0.0 && fNow < m_fLastSendTime + SEND_INTERVAL)
		return;
	m_fLastSendTime = (m_fLastSendTime < 0.0 || fNow - m_fLastSendTime > SEND_INTERVAL * 3.0)
		? fNow									/* 처음이거나 오래 멈췄다 오면(로딩 등) 지금부터 다시 */
		: m_fLastSendTime + SEND_INTERVAL;

	auto State = Make_Packet<PKT_STATE>(PACKET_TYPE::STATE);
	State.iTimeMs = static_cast<uint32_t>(fNow * 1000.0);
	State.Place = Get_Place();
	State.iDir = fDir < 0.f ? -1 : 1;
	State.iFlags = isHittable ? STATE_FLAG_HITTABLE : 0;
	State.fX = vPos.x;
	State.fY = vPos.y;
	State.fZ = vPos.z;
	State.fClipTime = fClipTime;
	State.iLevelTimeMs = static_cast<uint32_t>((fNow - m_fLevelEnterTime) * 1000.0);
	State.iHP = static_cast<uint16_t>(clamp(iHP, 0, 0xFFFF));
	State.iMaxHP = static_cast<uint16_t>(clamp(iMaxHP, 0, 0xFFFF));
	Copy_Name(State.szClip, sizeof(State.szClip), strClip.c_str());
	copy(Buffs.begin(), Buffs.end(), State.Buffs);

	if (CGameInstance::Get().Net_Send(&State, sizeof(State)))
		++m_iNumSent;
}

bool_t CNetSync::Sample_Pose(uint16_t iID, REMOTE_POSE& Out) const
{
	const MEMBER* pMember = Find_Member(iID);
	if (!pMember || pMember->Snapshots.empty())
		return false;

	const deque<SNAPSHOT>& Snaps = pMember->Snapshots;

	/* 그릴 시각을 상대 시계로: 지금 - 시계 차 - 지연 */
	const f64_t fRenderTime = Get_RenderTime(*pMember);

	/* fRenderTime을 사이에 둔 두 스냅숏 [i, i+1] 찾기 */
	size_t i = 0;
	while (i + 1 < Snaps.size() && Snaps[i + 1].fTime <= fRenderTime)
		++i;

	const SNAPSHOT& A = Snaps[i];
	Out.fDir = A.fDir;
	Out.isHittable = A.isHittable;
	Out.Buffs = A.Buffs;
	Out.strClip = A.strClip;

	if (i + 1 >= Snaps.size() || fRenderTime <= A.fTime)
	{
		/* 그릴 시각이 받은 것보다 앞(처음) 또는 뒤(다음 패킷이 늦음): 그 스냅숏에 멈춰 있는다.
		   예측(외삽)은 하지 않는다 → 상대가 멈췄는데 앞으로 미끄러져 가는 일이 없음. 애니메이션 시간만 잠깐(최대 0.25초) 흘려 준다 */
		Out.vPos = A.vPos;
		Out.fClipTime = A.fClipTime + static_cast<f32_t>(min(max(fRenderTime - A.fTime, 0.0), 0.25));
		return true;
	}

	/* 보간: A와 B 사이에서 fRenderTime이 차지하는 비율 t (0~1) */
	const SNAPSHOT& B = Snaps[i + 1];
	const f32_t t = static_cast<f32_t>((fRenderTime - A.fTime) / (B.fTime - A.fTime));
	/* 버프는 B 것: 버프를 거는 ACTION은 그 시각(A와 B 사이)에 걸리므로, A 것을 쓰면 방금 건 버프를 다음 프레임에 지웠다가 다시 만든다(깜빡임) */
	Out.Buffs = B.Buffs;
	XMStoreFloat3(&Out.vPos, XMVectorLerp(XMLoadFloat3(&A.vPos), XMLoadFloat3(&B.vPos), t));

	/* 클립 시간: A부터 흐른 만큼 더한다. B도 같은 클립인데 B의 시간이 더 작으면(히트스톱 등으로 멈춤) B를 넘지 않게 */
	Out.fClipTime = A.fClipTime + static_cast<f32_t>(fRenderTime - A.fTime);
	if (B.strClip == A.strClip && B.fClipTime >= A.fClipTime)
		Out.fClipTime = min(Out.fClipTime, B.fClipTime);

	return true;
}

const CNetSync::MEMBER* CNetSync::Find_Member(uint16_t iID) const
{
	for (auto& Member : m_Members)
		if (Member.iID == iID)
			return &Member;
	return nullptr;
}

CNetSync::MEMBER* CNetSync::Find_Member(uint16_t iID)
{
	return const_cast<MEMBER*>(static_cast<const CNetSync*>(this)->Find_Member(iID));
}

f64_t CNetSync::Now() const
{
	return chrono::duration<f64_t>(chrono::steady_clock::now() - m_StartTime).count();
}

void CNetSync::Reset_Party()
{
	m_iMyID = 0;
	m_Members.clear();
	m_iPartyID = 0;
	m_iPartyLeaderID = 0;
	m_PartyMembers.clear();
	m_iInviteFromID = 0;
}

void CNetSync::Add_Log(const char* pFormat, ...)
{
	char szLine[256];
	va_list Args;
	va_start(Args, pFormat);
	vsnprintf(szLine, sizeof(szLine), pFormat, Args);
	va_end(Args);

	m_Logs.push_back(szLine);
	while (m_Logs.size() > 12)
		m_Logs.pop_front();

	OutputDebugStringA(("[Net] " + string(szLine) + "\n").c_str());
}

#ifdef USE_IMGUI
void CNetSync::Render_ImGui()
{
	ImGui::SetNextWindowPos(ImVec2(940.f, 480.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(320.f, 220.f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Network"))
	{
		ImGui::End();
		return;
	}

	static const char* s_StateNames[] = { "IDLE", "CONNECTING", "CONNECTED", "CONNECT_FAILED", "DISCONNECTED" };
	const NET_STATE eState = CGameInstance::Get().Get_NetState();
	ImGui::Text("%s:%u  %s", m_strIP.c_str(), m_iPort, s_StateNames[ETOUI(eState)]);

	if (Is_Online())
	{
		ImGui::TextColored(ImVec4(0.4f, 1.f, 0.4f, 1.f), "Me #%u %s %s  보냄 %u", m_iMyID, Get_Name(m_iMyID).c_str(), m_strJob.c_str(), m_iNumSent);

		/* 파티 (스프라이트 UI가 생기기 전 확인용) */
		if (Is_InParty())
		{
			string strParty = "파티 " + to_string(m_iPartyID) + ":";
			for (uint16_t iID : m_PartyMembers)
				strParty += " " + Get_Name(iID) + (iID == m_iPartyLeaderID ? "(장)" : "");
			ImGui::TextUnformatted(strParty.c_str());
			ImGui::SameLine();
			if (ImGui::SmallButton("탈퇴"))
				Leave_Party();
		}
		if (m_iInviteFromID)
		{
			ImGui::TextColored(ImVec4(1.f, 0.9f, 0.3f, 1.f), "%s님의 초대 (%.0f초)", Get_Name(m_iInviteFromID).c_str(), max(0.f, PARTY_INVITE_TIME - Get_InviteElapsed()));
			ImGui::SameLine();
			if (ImGui::SmallButton("수락"))
				Answer_Invite(true);
			ImGui::SameLine();
			if (ImGui::SmallButton("거절"))
				Answer_Invite(false);
		}

		for (auto& Member : m_Members)
		{
			ImGui::PushID(Member.iID);
			if (Is_PartyLeader() && !Is_PartyMember(Member.iID) && ImGui::SmallButton("초대"))
				Invite_Party(Member.iID);
			ImGui::SameLine();
			ImGui::PopID();
			const char* pLevel = Member.Place.iLevel == 0xFF ? "?" : Get_LevelName(static_cast<LEVEL>(Member.Place.iLevel));
			ImGui::Text("#%u %s  [%s:%u]  받음 %u, 쌓인 스냅숏 %zu, 몬스터 상태 %u", Member.iID, Member.strName.c_str(), pLevel, Member.Place.iInstance, Member.iNumStates, Member.Snapshots.size(), Member.iNumMonsterStates);
		}
	}
	else
		ImGui::TextDisabled("offline");

	if (eState == NET_STATE::CONNECTED || eState == NET_STATE::CONNECTING)
	{
		if (ImGui::Button("Disconnect"))
			Disconnect();
	}
	else if (ImGui::Button("Connect"))
		Connect();

	ImGui::Separator();
	for (auto& strLine : m_Logs)
		ImGui::TextUnformatted(strLine.c_str());

	ImGui::End();
}
#endif
