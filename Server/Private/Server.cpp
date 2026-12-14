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

		Log("서버 시작: %s:%u, 프로토콜 버전 %u, 최대 %u명", strBindIP.c_str(), iPort, PROTOCOL_VERSION, MAX_PARTY);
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
			auto Leave = Make_Packet<PKT_S_LEAVE>(PACKET_TYPE::S_LEAVE);
			Leave.iID = pSession->Get_ID();
			Send_To_Others(pSession, &Leave, sizeof(Leave));
		}

		m_iNumPlayers = Count_Players();
		Log("나감   #%u (%s)  인원 %u명", pSession->Get_ID(), pSession->Get_Job().c_str(), m_iNumPlayers.load());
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

		/* 서버가 직접 처리하지 않는 패킷은 다른 사람에게 전달(릴레이). 서버는 내용을 해석하지 않으므로 패킷이 늘어도 서버 코드는 거의 안 바뀐다.
		   단, 머리 뒤 보낸 사람 ID 칸은 서버가 아는 진짜 ID로 덮어쓴다 (클라가 다른 사람인 척 보내도 소용없게) */
		if (Packet.Bytes.size() < sizeof(RELAY_HEADER))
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
		if (Count_Players() >= MAX_PARTY)
		{
			Reject.eReason = REJECT_REASON::FULL;
			Send_To(pSession, &Reject, sizeof(Reject));
			Log("거절   #%u 인원 초과", pSession->Get_ID());
			return;
		}

		const std::string strJob = Read_Name(pHello->szJob, sizeof(pHello->szJob));

		/* 1) 새 사람에게: 네 ID + 이미 있는 사람들 */
		auto Welcome = Make_Packet<PKT_S_WELCOME>(PACKET_TYPE::S_WELCOME);
		Welcome.iMyID = pSession->Get_ID();
		for (auto& pOther : m_Sessions)
		{
			if (!pOther->Is_Joined() || Welcome.iNumOthers >= MAX_PARTY)
				continue;
			PARTY_MEMBER& Member = Welcome.Others[Welcome.iNumOthers++];
			Member.iID = pOther->Get_ID();
			Copy_Name(Member.szJob, sizeof(Member.szJob), pOther->Get_Job().c_str());
		}
		Send_To(pSession, &Welcome, sizeof(Welcome));

		/* 2) 이미 있는 사람들에게: 새 사람이 들어옴 */
		auto Join = Make_Packet<PKT_S_JOIN>(PACKET_TYPE::S_JOIN);
		Join.Member.iID = pSession->Get_ID();
		Copy_Name(Join.Member.szJob, sizeof(Join.Member.szJob), strJob.c_str());
		Send_To_Others(pSession, &Join, sizeof(Join));

		/* 순서 주의: 참가 표시를 WELCOME·JOIN을 다 보낸 뒤에 한다 → 위의 "다른 사람" 목록에 자기 자신이 섞이지 않음.
		   로직 스레드 하나에서 차례로 처리하므로 그 사이에 다른 사람의 HELLO가 끼어들 수 없다 */
		pSession->Set_Joined(strJob);
		m_iNumPlayers = Count_Players();
		Log("참가   #%u %s  인원 %u명", pSession->Get_ID(), strJob.c_str(), m_iNumPlayers.load());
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
