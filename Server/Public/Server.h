#pragma once

#include "Server_Defines.h"

namespace Server
{
	/* 2인 파티 서버 (스레드 구조)

	   [접속 받기 스레드 1개]  accept에서 기다림 → 새 연결마다 CSession 만들고 수신 스레드 시작 → CONNECTED 이벤트
	   [수신 스레드 세션마다]   recv → 패킷 조립 → PACKET 이벤트 / 끊기면 DISCONNECTED 이벤트
	   [로직 스레드 1개]       이벤트 큐에서 꺼내 순서대로 처리: 참가(HELLO), 나감, 파티, 다른 패킷은 다른 사람에게 전달(릴레이)

	   왜 로직을 스레드 하나로 모으나
	   - 세션 목록·참가 정보를 로직 스레드만 만지므로 그 자료에 락이 필요 없다 (락이 없으면 데드락도 없다)
	   - 모든 일이 큐에 들어온 순서대로 처리되어 "A 참가 처리 중에 B 패킷이 끼어드는" 순서 문제가 없다
	   - 송신도 로직 스레드만 하므로 세션별 송신 락이 필요 없다
	   - 스레드 사이에 공유하는 것은 이벤트 큐(락 1개)와 통계 숫자(atomic)뿐
	   한계: 한 클라에게 send가 오래 막히면 로직 전체가 기다린다. 2명·같은 PC라 문제없고,
	   많은 인원이라면 세션별 송신 큐 + IOCP(비동기 입출력)로 바꾼다 */
	class CServer final
	{
	public:
		typedef struct tagStats
		{
			uint32_t iNumSessions = 0;		/* 연결 수 (참가 전 포함) */
			uint32_t iNumPlayers = 0;		/* 참가(HELLO 완료) 인원 */
			uint32_t iNumParties = 0;
			uint64_t iPacketsIn = 0;		/* 지금까지 받은 패킷 수 */
			uint64_t iPacketsOut = 0;		/* 지금까지 보낸 패킷 수 */
		} STATS;

	private:
		CServer() = default;

	public:
		~CServer();

	public:
		/* 포트를 열고 스레드를 시작한다. 실패(포트 사용 중·주소 잘못됨)면 nullptr
		   strBindIP: 어느 주소로 오는 연결을 받을지.
		     "127.0.0.1"(기본) = 이 PC 안에서 오는 연결만. 방화벽을 거치지 않아 Windows 보안 허용 창이 안 뜬다
		     "0.0.0.0" = 이 PC의 모든 주소(다른 PC에서도 접속 가능). 방화벽 허용이 필요하다 */
		static std::unique_ptr<CServer> Create(uint16_t iPort, const std::string& strBindIP = "127.0.0.1");

		/* 모든 스레드를 멈추고 연결을 닫는다. 여러 번 불러도 됨 */
		void Stop();

		STATS Get_Stats() const;

		/* 초대 만료 시간(ms). 기본 = 클라 창 시간 + 1초. 테스트가 짧게 바꾼다 */
		void Set_InviteTimeout(uint32_t iMs) { m_iInviteTimeoutMs = iMs; }

	private:
		bool Initialize(uint16_t iPort, const std::string& strBindIP);

		void Accept_Loop();
		void Logic_Loop();

		/* 로직 스레드 */
		void Handle_Event(SERVER_EVENT& Event);
		void On_Connected(const std::shared_ptr<CSession>& pSession);
		void On_Disconnected(const std::shared_ptr<CSession>& pSession);
		void On_Packet(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet);
		void On_Hello(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet);

		/* ---- 파티 (로직 스레드 전용 → 락 없음) ----
		   파티 = 번호 + 파티장 + 파티원 목록(들어온 순서). 초대는 대기 목록에 두었다가 답이 오거나 시간이 지나면 지운다.
		   초대는 보내는 사람·받는 사람 모두 한 번에 하나만 → 대기 중인 초대들이 동시에 수락돼 인원을 넘는 일이 없다 */
		typedef struct tagParty
		{
			uint16_t				iID = 0;
			uint16_t				iLeaderID = 0;
			std::vector<uint16_t>	Members;
		} PARTY;

		typedef struct tagInvite
		{
			uint16_t				iFromID = 0;
			uint16_t				iToID = 0;
			std::chrono::steady_clock::time_point Expire;
		} INVITE;

		void On_PartyInvite(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet);
		void On_PartyAnswer(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet);
		void On_DungeonEnter(const std::shared_ptr<CSession>& pSession, const NET_PACKET& Packet);
		void Leave_Party(uint16_t iID);					/* 탈퇴·끊김 공통. 파티장이면 다음 사람이 파티장, 1명 남으면 해산 */
		void Cancel_Invites(uint16_t iID);				/* 그 사람이 보냈거나 받은 대기 초대 정리 (끊김) */
		void Update_Invites();							/* 시간 지난 초대 → 초대한 사람에게 TIMEOUT */
		std::optional<PARTY_RESULT> Check_Invite(uint16_t iFromID, uint16_t iToID);	/* 초대할 수 없으면 그 이유, 가능하면 비어 있음 */
		PARTY* Find_Party(uint16_t iMemberID);
		std::shared_ptr<CSession> Find_Session(uint16_t iID) const;
		void Send_PartyUpdate(const PARTY& Party);
		void Send_NoParty(uint16_t iID);
		void Send_PartyResult(uint16_t iToID, uint16_t iTargetID, PARTY_RESULT eResult);

		void Send_To(const std::shared_ptr<CSession>& pSession, const void* pPacket, uint32_t iSize);
		void Send_To_Others(const std::shared_ptr<CSession>& pExcept, const void* pPacket, uint32_t iSize);
		uint32_t Count_Players() const;

	private:
		bool							m_isWSAReady = false;
		SOCKET							m_ListenSocket = INVALID_SOCKET;
		std::thread						m_AcceptThread;
		std::thread						m_LogicThread;
		std::atomic<bool>				m_isRunning = false;

		CMessageQueue<SERVER_EVENT>		m_Events;			/* 네트워크 스레드들 → 로직 스레드 */
		std::vector<std::shared_ptr<CSession>> m_Sessions;	/* 로직 스레드 전용 */
		uint16_t						m_iNextID = 1;		/* 접속 받기 스레드 전용 */

		std::vector<PARTY>				m_Parties;			/* 로직 스레드 전용 */
		std::vector<INVITE>				m_Invites;			/* 로직 스레드 전용 */
		uint16_t						m_iNextPartyID = 1;
		std::atomic<uint32_t>			m_iInviteTimeoutMs = static_cast<uint32_t>(Client::PARTY_INVITE_TIME * 1000.f) + 1000;

		std::atomic<uint32_t>			m_iNumSessions = 0;	/* 통계: 로직 스레드가 쓰고 메인 스레드가 읽음 */
		std::atomic<uint32_t>			m_iNumPlayers = 0;
		std::atomic<uint32_t>			m_iNumParties = 0;
		std::atomic<uint64_t>			m_iPacketsIn = 0;
		std::atomic<uint64_t>			m_iPacketsOut = 0;
	};
}
