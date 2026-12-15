#include "Server.h"
#include "Session.h"

using namespace Client;		/* Packet.h: 패킷 종류·구조체 */

namespace Server
{
	CServer::~CServer()
	{
		Stop();

		if (m_isWSAReady)
			WSACleanup();
	}

	std::unique_ptr<CServer> CServer::Create(uint16_t iPort, const std::string& strBindIP)
	{
		auto pServer = std::unique_ptr<CServer>(new CServer());
		if (!pServer->Initialize(iPort, strBindIP))
			return nullptr;
		return pServer;
	}

	bool CServer::Initialize(uint16_t iPort, const std::string& strBindIP)
	{
		WSADATA WsaData;
		if (WSAStartup(MAKEWORD(2, 2), &WsaData) != 0)
			return false;
		m_isWSAReady = true;

		/* 1) socket: 전화기 마련 */
		m_ListenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (m_ListenSocket == INVALID_SOCKET)
			return false;

		/* 2) bind: strBindIP의 iPort번으로 오는 연결은 이 소켓으로 (전화번호 등록)
		      127.0.0.1(루프백) = 이 PC 안에서만. 0.0.0.0 = 모든 네트워크 카드(외부 PC 포함 → Windows 방화벽이 허용을 물어봄)
		      ::bind = 소켓 함수 (std::bind와 헷갈리지 않게 항상 :: 를 붙임) */
		SOCKADDR_IN Addr = {};
		Addr.sin_family = AF_INET;
		Addr.sin_port = htons(iPort);
		if (inet_pton(AF_INET, strBindIP.c_str(), &Addr.sin_addr) != 1)
		{
			Log("주소가 잘못됨: %s", strBindIP.c_str());
			return false;
		}
		if (::bind(m_ListenSocket, reinterpret_cast<const SOCKADDR*>(&Addr), static_cast<int>(sizeof(Addr))) == SOCKET_ERROR)
		{
			Log("bind 실패 (포트 %u, 오류 %d). 이미 서버가 켜져 있지 않은지 확인", iPort, WSAGetLastError());
			return false;
		}

		/* 3) listen: 벨 켜기. 이제부터 클라의 connect를 받아 둔다 */
		if (listen(m_ListenSocket, SOMAXCONN) == SOCKET_ERROR)
			return false;

		m_isRunning = true;
		m_LogicThread = std::thread(&CServer::Logic_Loop, this);
		m_AcceptThread = std::thread(&CServer::Accept_Loop, this);

		Log("서버 시작: %s:%u, 프로토콜 버전 %u, 최대 %u명", strBindIP.c_str(), iPort, PROTOCOL_VERSION, MAX_PLAYERS);
		return true;
	}

	void CServer::Stop()
	{
		if (!m_isRunning.exchange(false))
			return;

		/* 종료 순서
		   1) 대기 소켓 닫기 → accept에서 기다리던 접속 받기 스레드가 깨어나 끝남 → join
		   2) 로직 스레드: m_isRunning을 보고 0.1초 안에 끝남 → join
		   3) 이제 남은 스레드는 세션 수신 스레드뿐. 큐에 남은 CONNECTED 세션까지 모아 전부 Close → Join */
		closesocket(m_ListenSocket);
		m_ListenSocket = INVALID_SOCKET;
		if (m_AcceptThread.joinable())
			m_AcceptThread.join();

		if (m_LogicThread.joinable())
			m_LogicThread.join();

		std::vector<SERVER_EVENT> Rest;
		m_Events.Pop_All(Rest);
		for (auto& Event : Rest)
			if (Event.eType == SERVER_EVENT::TYPE::CONNECTED)
				m_Sessions.push_back(Event.pSession);

		for (auto& pSession : m_Sessions)
			pSession->Close();
		for (auto& pSession : m_Sessions)
			pSession->Join();

		m_Sessions.clear();
		m_Events.Clear();
		m_iNumSessions = 0;
		m_iNumPlayers = 0;
		Log("서버 종료");
	}

	CServer::STATS CServer::Get_Stats() const
	{
		STATS Stats;
		Stats.iNumSessions = m_iNumSessions;
		Stats.iNumPlayers = m_iNumPlayers;
		Stats.iNumParties = m_iNumParties;
		Stats.iPacketsIn = m_iPacketsIn;
		Stats.iPacketsOut = m_iPacketsOut;
		return Stats;
	}

	/* ---------- 접속 받기 스레드 ---------- */
	void CServer::Accept_Loop()
	{
		while (m_isRunning)
		{
			/* 4) accept: 전화 받기. 새 연결이 올 때까지 멈춰 있다가, 그 손님 전용 새 소켓을 돌려준다
			      (대기 소켓은 계속 다음 손님을 받는 데 쓴다) */
			SOCKADDR_IN Addr = {};
			int iAddrLen = sizeof(Addr);
			const SOCKET ClientSocket = accept(m_ListenSocket, reinterpret_cast<SOCKADDR*>(&Addr), &iAddrLen);
			if (ClientSocket == INVALID_SOCKET)
			{
				if (!m_isRunning)
					break;		/* Stop이 대기 소켓을 닫음 */
				Log("accept 오류 %d", WSAGetLastError());
				continue;
			}

			Engine::Net_SetNoDelay(ClientSocket);

			char szIP[INET_ADDRSTRLEN] = {};
			inet_ntop(AF_INET, &Addr.sin_addr, szIP, sizeof(szIP));
			const std::string strAddress = std::string(szIP) + ":" + std::to_string(ntohs(Addr.sin_port));

			auto pSession = std::make_shared<CSession>(ClientSocket, m_iNextID++, strAddress);

			/* CONNECTED를 먼저 넣고 수신 스레드를 시작한다 → 로직 스레드는 항상 CONNECTED를 PACKET·DISCONNECTED보다 먼저 받는다 */
			SERVER_EVENT Event;
			Event.eType = SERVER_EVENT::TYPE::CONNECTED;
			Event.pSession = pSession;
			m_Events.Push(std::move(Event));

			pSession->Start(m_Events);
		}
	}

	/* ---------- 로직 스레드 ---------- */
	void CServer::Logic_Loop()
	{
		std::vector<SERVER_EVENT> Events;

		while (m_isRunning)
		{
			/* 일이 없으면 최대 0.1초 잠든다(CPU 0%). 이벤트가 들어오면 Push가 바로 깨운다 */
			Events.clear();
			m_Events.Wait_Pop_All(Events, 100);

			for (auto& Event : Events)
				Handle_Event(Event);

			Update_Invites();		/* 이벤트가 없어도 0.1초마다 돈다 → 초대 만료를 0.1초 단위로 확인 */
		}
	}

	void CServer::Handle_Event(SERVER_EVENT& Event)
	{
		switch (Event.eType)
		{
		case SERVER_EVENT::TYPE::CONNECTED:		On_Connected(Event.pSession); break;
		case SERVER_EVENT::TYPE::DISCONNECTED:	On_Disconnected(Event.pSession); break;
		case SERVER_EVENT::TYPE::PACKET:
			++m_iPacketsIn;
			On_Packet(Event.pSession, Event.Packet);
			break;
		}
	}

	void CServer::On_Connected(const std::shared_ptr<CSession>& pSession)
	{
		m_Sessions.push_back(pSession);
		m_iNumSessions = static_cast<uint32_t>(m_Sessions.size());
		Log("접속   #%u (%s)  연결 %zu개", pSession->Get_ID(), pSession->Get_Address().c_str(), m_Sessions.size());
	}

	void CServer::On_Disconnected(const std::shared_ptr<CSession>& pSession)
	{
		/* 수신 스레드는 DISCONNECTED를 넣고 바로 끝나므로 Join은 금방 돌아온다. 그 뒤 소켓을 닫는다 */
		pSession->Join();
		pSession->Close();

		m_Sessions.erase(std::remove(m_Sessions.begin(), m_Sessions.end(), pSession), m_Sessions.end());
		m_iNumSessions = static_cast<uint32_t>(m_Sessions.size());

		if (pSession->Is_Joined())
		{
			/* 파티·초대에서 먼저 뺀다 (남은 파티원이 UPDATE를 받은 뒤 LEAVE) */
			Cancel_Invites(pSession->Get_ID());
			Leave_Party(pSession->Get_ID());

			auto Leave = Make_Packet<PKT_S_LEAVE>(PACKET_TYPE::S_LEAVE);
			Leave.iID = pSession->Get_ID();
			Send_To_Others(pSession, &Leave, sizeof(Leave));
		}

		m_iNumPlayers = Count_Players();
		Log("나감   #%u %s  인원 %u명", pSession->Get_ID(), pSession->Get_Name().c_str(), m_iNumPlayers.load());
	}

	void CServer::On_Packet(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet)
	{
		const auto eType = static_cast<PACKET_TYPE>(Packet.iType);

		if (eType == PACKET_TYPE::C_HELLO)
		{
			On_Hello(pSession, Packet);
			return;
		}

		/* 참가 전에 보낸 게임 패킷은 버린다 (HELLO가 먼저여야 함) */
		if (!pSession->Is_Joined())
			return;

		switch (eType)
		{
		case PACKET_TYPE::C_PARTY_INVITE:	On_PartyInvite(pSession, Packet); return;
		case PACKET_TYPE::C_PARTY_ANSWER:	On_PartyAnswer(pSession, Packet); return;
		case PACKET_TYPE::C_PARTY_LEAVE:	Leave_Party(pSession->Get_ID()); return;
		case PACKET_TYPE::C_DUNGEON_ENTER:	On_DungeonEnter(pSession, Packet); return;
		default: break;
		}

		/* 서버가 직접 처리하지 않는 패킷은 다른 사람에게 전달(릴레이). 서버는 내용을 해석하지 않으므로 패킷이 늘어도 서버 코드는 거의 안 바뀐다.
		   - 릴레이는 STATE(100)부터만. 그 아래는 서버만 보내는 종류(S_JOIN, S_DUNGEON_ENTER 등)라서 클라가 보낸 것을 전달하면 위조가 된다
		   - 머리 뒤 보낸 사람 ID 칸은 서버가 아는 진짜 ID로 덮어쓴다 (클라가 다른 사람인 척 보내도 소용없게) */
		if (Packet.iType < static_cast<uint16_t>(PACKET_TYPE::STATE) || Packet.Bytes.size() < sizeof(RELAY_HEADER))
			return;

		std::vector<char> Bytes = Packet.Bytes;
		const uint16_t iSenderID = pSession->Get_ID();
		std::memcpy(Bytes.data() + offsetof(RELAY_HEADER, iSenderID), &iSenderID, sizeof(iSenderID));
		Send_To_Others(pSession, Bytes.data(), static_cast<uint32_t>(Bytes.size()));
	}

	void CServer::On_Hello(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet)
	{
		const PKT_C_HELLO* pHello = Packet.As<PKT_C_HELLO>();
		if (!pHello || pSession->Is_Joined())
			return;

		/* 거절: 알리기만 하고 연결은 클라가 끊는다.
		   서버가 바로 closesocket하면, 클라가 REJECT를 읽기 전에 연결 리셋이 먼저 가서 이유를 못 받을 수 있다 */
		auto Reject = Make_Packet<PKT_S_REJECT>(PACKET_TYPE::S_REJECT);
		if (pHello->iVersion != PROTOCOL_VERSION)
		{
			Reject.eReason = REJECT_REASON::VERSION;
			Send_To(pSession, &Reject, sizeof(Reject));
			Log("거절   #%u 버전 다름 (클라 %u, 서버 %u)", pSession->Get_ID(), pHello->iVersion, PROTOCOL_VERSION);
			return;
		}
		if (Count_Players() >= MAX_PLAYERS)
		{
			Reject.eReason = REJECT_REASON::FULL;
			Send_To(pSession, &Reject, sizeof(Reject));
			Log("거절   #%u 인원 초과", pSession->Get_ID());
			return;
		}

		const std::string strJob = Read_Name(pHello->szJob, sizeof(pHello->szJob));
		std::string strName = Read_Name(pHello->szName, sizeof(pHello->szName));
		if (strName.empty())
			strName = "#" + std::to_string(pSession->Get_ID());

		/* 1) 새 사람에게: 네 ID + 이미 있는 사람들 */
		auto Welcome = Make_Packet<PKT_S_WELCOME>(PACKET_TYPE::S_WELCOME);
		Welcome.iMyID = pSession->Get_ID();
		for (auto& pOther : m_Sessions)
		{
			if (!pOther->Is_Joined() || Welcome.iNumOthers >= MAX_PLAYERS)
				continue;
			PLAYER_INFO& Member = Welcome.Others[Welcome.iNumOthers++];
			Member.iID = pOther->Get_ID();
			Copy_Name(Member.szJob, sizeof(Member.szJob), pOther->Get_Job().c_str());
			Copy_Name(Member.szName, sizeof(Member.szName), pOther->Get_Name().c_str());
		}
		Send_To(pSession, &Welcome, sizeof(Welcome));

		/* 2) 이미 있는 사람들에게: 새 사람이 들어옴 */
		auto Join = Make_Packet<PKT_S_JOIN>(PACKET_TYPE::S_JOIN);
		Join.Member.iID = pSession->Get_ID();
		Copy_Name(Join.Member.szJob, sizeof(Join.Member.szJob), strJob.c_str());
		Copy_Name(Join.Member.szName, sizeof(Join.Member.szName), strName.c_str());
		Send_To_Others(pSession, &Join, sizeof(Join));

		/* 순서 주의: 참가 표시를 WELCOME·JOIN을 다 보낸 뒤에 한다 → 위의 "다른 사람" 목록에 자기 자신이 섞이지 않음.
		   로직 스레드 하나에서 차례로 처리하므로 그 사이에 다른 사람의 HELLO가 끼어들 수 없다 */
		pSession->Set_Joined(strJob, strName);
		m_iNumPlayers = Count_Players();
		Log("참가   #%u %s %s  인원 %u명", pSession->Get_ID(), strName.c_str(), strJob.c_str(), m_iNumPlayers.load());
	}

	/* ---------- 파티 ---------- */
	std::optional<PARTY_RESULT> CServer::Check_Invite(uint16_t iFromID, uint16_t iToID)
	{
		const auto pTarget = Find_Session(iToID);
		if (iFromID == iToID || !pTarget || !pTarget->Is_Joined())
			return PARTY_RESULT::NOT_FOUND;

		const PARTY* pMyParty = Find_Party(iFromID);
		if (pMyParty && pMyParty->iLeaderID != iFromID)
			return PARTY_RESULT::NOT_LEADER;
		if (Find_Party(iToID))
			return PARTY_RESULT::IN_PARTY;
		if (pMyParty && pMyParty->Members.size() >= MAX_PARTY)
			return PARTY_RESULT::FULL;

		return std::nullopt;		/* 초대 가능 */
	}

	void CServer::On_PartyInvite(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet)
	{
		const PKT_C_PARTY_INVITE* pInvite = Packet.As<PKT_C_PARTY_INVITE>();
		if (!pInvite)
			return;

		const uint16_t iFromID = pSession->Get_ID(), iToID = pInvite->iTargetID;
		std::optional<PARTY_RESULT> eResult = Check_Invite(iFromID, iToID);

		/* 한 번에 하나: 내가 보낸 초대가 대기 중이거나, 상대가 다른 초대를 받고 있으면 안 됨 */
		const bool isBusy = std::any_of(m_Invites.begin(), m_Invites.end(), [&](const INVITE& Invite)
			{ return Invite.iFromID == iFromID || Invite.iToID == iToID || Invite.iToID == iFromID; });
		if (!eResult && isBusy)
			eResult = PARTY_RESULT::BUSY;

		if (eResult)
		{
			Send_PartyResult(iFromID, iToID, *eResult);
			Log("초대   #%u → #%u 안 됨 (%u)", iFromID, iToID, static_cast<uint32_t>(*eResult));
			return;
		}

		/* 서버 만료는 클라 창보다 1초 늦게 (클라가 10초에 자동 거절을 보내면 그게 먼저 도착하게) */
		INVITE Invite;
		Invite.iFromID = iFromID;
		Invite.iToID = iToID;
		Invite.Expire = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_iInviteTimeoutMs.load());
		m_Invites.push_back(Invite);

		auto Invited = Make_Packet<PKT_S_PARTY_INVITED>(PACKET_TYPE::S_PARTY_INVITED);
		Invited.iFromID = iFromID;
		Send_To(Find_Session(iToID), &Invited, sizeof(Invited));
		Log("초대   #%u → #%u", iFromID, iToID);
	}

	void CServer::On_PartyAnswer(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet)
	{
		const PKT_C_PARTY_ANSWER* pAnswer = Packet.As<PKT_C_PARTY_ANSWER>();
		if (!pAnswer)
			return;

		const uint16_t iToID = pSession->Get_ID(), iFromID = pAnswer->iFromID;
		auto iter = std::find_if(m_Invites.begin(), m_Invites.end(), [&](const INVITE& Invite)
			{ return Invite.iFromID == iFromID && Invite.iToID == iToID; });
		if (iter == m_Invites.end())
			return;		/* 이미 만료됐거나 초대한 사람이 나감 → 무시 */
		m_Invites.erase(iter);

		if (!pAnswer->isAccept)
		{
			Send_PartyResult(iFromID, iToID, PARTY_RESULT::DECLINED);
			Log("거절   #%u → #%u", iToID, iFromID);
			return;
		}

		/* 초대한 뒤 상황이 바뀌었을 수 있으므로 다시 검사 (예: 받은 사람이 그새 다른 사람과 파티를 만듦) */
		if (const std::optional<PARTY_RESULT> eResult = Check_Invite(iFromID, iToID))
		{
			Send_PartyResult(iFromID, iToID, *eResult);
			return;
		}

		/* 초대한 사람이 파티가 없었으면 지금 만든다 (초대한 사람 = 파티장) */
		PARTY* pParty = Find_Party(iFromID);
		if (!pParty)
		{
			PARTY NewParty;
			NewParty.iID = m_iNextPartyID++;
			if (m_iNextPartyID >= Client::PARTY_INSTANCE_BASE)	/* 인스턴스 번호 범위(0x8000 + 번호)를 넘지 않게 */
				m_iNextPartyID = 1;
			NewParty.iLeaderID = iFromID;
			NewParty.Members.push_back(iFromID);
			m_Parties.push_back(NewParty);
			pParty = &m_Parties.back();
			m_iNumParties = static_cast<uint32_t>(m_Parties.size());
		}
		pParty->Members.push_back(iToID);
		Send_PartyUpdate(*pParty);
		Log("파티   %u번: #%u 들어옴 (%zu명, 파티장 #%u)", pParty->iID, iToID, pParty->Members.size(), pParty->iLeaderID);
	}

	void CServer::On_DungeonEnter(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet)
	{
		const PKT_C_DUNGEON_ENTER* pEnter = Packet.As<PKT_C_DUNGEON_ENTER>();
		if (!pEnter)
			return;

		/* 파티장 또는 혼자만. 파티원이 보낸 것은 무시 (클라도 파티원에게는 입구가 반응하지 않게 막지만, 서버가 한 번 더 막는다) */
		const PARTY* pParty = Find_Party(pSession->Get_ID());
		if (pParty && pParty->iLeaderID != pSession->Get_ID())
			return;

		auto Enter = Make_Packet<PKT_S_DUNGEON_ENTER>(PACKET_TYPE::S_DUNGEON_ENTER);
		Enter.iPartyID = pParty ? pParty->iID : 0;
		Copy_Name(Enter.szLevelFile, sizeof(Enter.szLevelFile), Read_Name(pEnter->szLevelFile, sizeof(pEnter->szLevelFile)).c_str());

		if (!pParty)
		{
			Send_To(pSession, &Enter, sizeof(Enter));
			return;
		}
		for (uint16_t iID : pParty->Members)
			if (auto pMember = Find_Session(iID))
				Send_To(pMember, &Enter, sizeof(Enter));
		Log("던전   %u번 파티 → %s (%zu명)", pParty->iID, Enter.szLevelFile, pParty->Members.size());
	}

	void CServer::Leave_Party(uint16_t iID)
	{
		auto iter = std::find_if(m_Parties.begin(), m_Parties.end(), [iID](const PARTY& Party)
			{ return std::find(Party.Members.begin(), Party.Members.end(), iID) != Party.Members.end(); });
		if (iter == m_Parties.end())
			return;

		PARTY& Party = *iter;
		Party.Members.erase(std::remove(Party.Members.begin(), Party.Members.end(), iID), Party.Members.end());
		Send_NoParty(iID);

		if (Party.Members.size() <= 1)
		{
			/* 혼자 남으면 해산 */
			for (uint16_t iRest : Party.Members)
				Send_NoParty(iRest);
			Log("파티   %u번 해산 (#%u 나감)", Party.iID, iID);
			m_Parties.erase(iter);
			m_iNumParties = static_cast<uint32_t>(m_Parties.size());
			return;
		}

		/* 파티장이 나가면 가장 먼저 들어온 사람이 파티장 */
		if (Party.iLeaderID == iID)
			Party.iLeaderID = Party.Members.front();
		Send_PartyUpdate(Party);
		Log("파티   %u번: #%u 나감 (%zu명, 파티장 #%u)", Party.iID, iID, Party.Members.size(), Party.iLeaderID);
	}

	void CServer::Cancel_Invites(uint16_t iID)
	{
		for (auto iter = m_Invites.begin(); iter != m_Invites.end();)
		{
			if (iter->iToID == iID)
			{
				Send_PartyResult(iter->iFromID, iID, PARTY_RESULT::NOT_FOUND);	/* 초대받은 사람이 나감 */
				iter = m_Invites.erase(iter);
			}
			else if (iter->iFromID == iID)
				iter = m_Invites.erase(iter);		/* 받은 사람의 창은 시간이 지나면 닫힘, 답은 무시됨 */
			else
				++iter;
		}
	}

	void CServer::Update_Invites()
	{
		const auto Now = std::chrono::steady_clock::now();
		for (auto iter = m_Invites.begin(); iter != m_Invites.end();)
		{
			if (Now < iter->Expire)
			{
				++iter;
				continue;
			}
			Send_PartyResult(iter->iFromID, iter->iToID, PARTY_RESULT::TIMEOUT);
			iter = m_Invites.erase(iter);
		}
	}

	CServer::PARTY* CServer::Find_Party(uint16_t iMemberID)
	{
		for (auto& Party : m_Parties)
			if (std::find(Party.Members.begin(), Party.Members.end(), iMemberID) != Party.Members.end())
				return &Party;
		return nullptr;
	}

	std::shared_ptr<CSession> CServer::Find_Session(uint16_t iID) const
	{
		for (auto& pSession : m_Sessions)
			if (pSession->Get_ID() == iID)
				return pSession;
		return nullptr;
	}

	void CServer::Send_PartyUpdate(const PARTY& Party)
	{
		auto Update = Make_Packet<PKT_S_PARTY_UPDATE>(PACKET_TYPE::S_PARTY_UPDATE);
		Update.iPartyID = Party.iID;
		Update.iLeaderID = Party.iLeaderID;
		for (uint16_t iID : Party.Members)
			if (Update.iCount < MAX_PARTY)
				Update.Members[Update.iCount++] = iID;

		for (uint16_t iID : Party.Members)
			if (auto pMember = Find_Session(iID))
				Send_To(pMember, &Update, sizeof(Update));
	}

	void CServer::Send_NoParty(uint16_t iID)
	{
		auto pSession = Find_Session(iID);
		if (!pSession)
			return;		/* 끊긴 사람 (On_Disconnected에서 이미 목록에서 빠짐) */
		auto Update = Make_Packet<PKT_S_PARTY_UPDATE>(PACKET_TYPE::S_PARTY_UPDATE);
		Send_To(pSession, &Update, sizeof(Update));
	}

	void CServer::Send_PartyResult(uint16_t iToID, uint16_t iTargetID, PARTY_RESULT eResult)
	{
		auto pSession = Find_Session(iToID);
		if (!pSession)
			return;
		auto Result = Make_Packet<PKT_S_PARTY_RESULT>(PACKET_TYPE::S_PARTY_RESULT);
		Result.iTargetID = iTargetID;
		Result.eResult = eResult;
		Send_To(pSession, &Result, sizeof(Result));
	}

	void CServer::Send_To(const std::shared_ptr<CSession>& pSession, const void* pPacket, uint32_t iSize)
	{
		if (pSession->Send(pPacket, iSize))
		{
			++m_iPacketsOut;
			return;
		}

		/* 보내기 실패 = 연결이 끊긴 것. 닫으면 수신 스레드가 깨어나 DISCONNECTED → On_Disconnected에서 정리 */
		pSession->Close();
	}

	void CServer::Send_To_Others(const std::shared_ptr<CSession>& pExcept, const void* pPacket, uint32_t iSize)
	{
		for (auto& pSession : m_Sessions)
		{
			if (pSession != pExcept && pSession->Is_Joined())
				Send_To(pSession, pPacket, iSize);
		}
	}

	uint32_t CServer::Count_Players() const
	{
		uint32_t iCount = 0;
		for (auto& pSession : m_Sessions)
			iCount += pSession->Is_Joined() ? 1 : 0;
		return iCount;
	}
}
