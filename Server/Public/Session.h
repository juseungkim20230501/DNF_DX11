#pragma once

#include "Server_Defines.h"

namespace Server
{
	/* 접속한 클라이언트 하나 (서버 쪽에서 본 연결)

	   스레드
	   - 수신 스레드(세션마다 1개): recv → 조립 → 서버 이벤트 큐에 Push. 이것만 한다
	   - 로직 스레드(서버에 1개): Send, Close, Join, 게임 정보(참가 여부·직업) 읽고 쓰기
	   → 로직 정보와 송신은 로직 스레드 하나만 만지므로 락이 없다. 두 스레드 사이는 큐(락 1개)로만 주고받는다

	   수명: shared_ptr. 서버의 세션 목록과 큐 안의 이벤트가 들고 있다.
	   로직 스레드가 Join(수신 스레드 끝날 때까지 기다림)한 뒤에만 목록에서 빼므로, 수신 스레드가 도는 동안 객체가 사라지지 않는다 */
	class CSession final : public std::enable_shared_from_this<CSession>
	{
	public:
		CSession(SOCKET Socket, uint16_t iID, const std::string& strAddress);
		~CSession();

		CSession(const CSession&) = delete;
		CSession& operator=(const CSession&) = delete;

	public:
		/* 수신 스레드 시작 (접속 받기 스레드가 부름) */
		void Start(CMessageQueue<SERVER_EVENT>& Events);

		/* ----- 아래는 로직 스레드 전용 ----- */
		bool Send(const void* pPacket, uint32_t iSize);
		void Close();			/* 정상 종료 신호 + 소켓 닫기. 수신 스레드가 recv에서 깨어나 DISCONNECTED를 보낸다. 여러 번 불러도 됨 */
		void Join();			/* 수신 스레드가 끝날 때까지 기다림 */

		uint16_t Get_ID() const { return m_iID; }
		const std::string& Get_Address() const { return m_strAddress; }

		bool Is_Joined() const { return m_isJoined; }
		const std::string& Get_Job() const { return m_strJob; }
		const std::string& Get_Name() const { return m_strName; }
		void Set_Joined(const std::string& strJob, const std::string& strName) { m_isJoined = true; m_strJob = strJob; m_strName = strName; }

	private:
		void Receive_Loop(SOCKET Socket, CMessageQueue<SERVER_EVENT>* pEvents);

	private:
		SOCKET				m_Socket = INVALID_SOCKET;		/* 로직 스레드만 읽고 씀. 수신 스레드는 시작할 때 받은 복사본 사용 */
		const uint16_t		m_iID;
		const std::string	m_strAddress;
		std::thread			m_Thread;
		CPacketAssembler	m_Assembler;					/* 수신 스레드 전용 */

		bool				m_isJoined = false;				/* HELLO를 받아 파티에 들어왔나 (로직 스레드 전용) */
		std::string			m_strJob;
		std::string			m_strName;
	};
}
