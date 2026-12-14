#include "Session.h"

namespace Server
{
	CSession::CSession(SOCKET Socket, uint16_t iID, const std::string& strAddress)
		: m_Socket(Socket), m_iID(iID), m_strAddress(strAddress)
	{
	}

	CSession::~CSession()
	{
		Close();
		Join();
	}

	void CSession::Start(CMessageQueue<SERVER_EVENT>& Events)
	{
		/* 소켓 값은 인자로 복사해 넘긴다. 로직 스레드가 Close에서 m_Socket을 바꾸므로 수신 스레드는 멤버를 읽지 않는다 */
		m_Thread = std::thread(&CSession::Receive_Loop, this, m_Socket, &Events);
	}

	bool CSession::Send(const void* pPacket, uint32_t iSize)
	{
		if (m_Socket == INVALID_SOCKET)
			return false;
		return Engine::Net_SendAll(m_Socket, static_cast<const char*>(pPacket), static_cast<int>(iSize));
	}

	void CSession::Close()
	{
		if (m_Socket == INVALID_SOCKET)
			return;

		/* 클라 CNetClient::Disconnect와 같은 이유:
		   SD_SEND = 상대에게 정상 종료(recv 0)를 먼저 알림, closesocket = 이 세션의 수신 스레드를 recv에서 깨움 */
		shutdown(m_Socket, SD_SEND);
		closesocket(m_Socket);
		m_Socket = INVALID_SOCKET;
	}

	void CSession::Join()
	{
		if (!m_Thread.joinable())
			return;

		/* 안전장치: 수신 스레드 자신이 마지막 shared_ptr을 놓아 소멸자가 그 스레드에서 불리면 자기 자신을 join할 수 없다(예외).
		   정상 흐름에서는 로직 스레드가 Join한 뒤에만 놓으므로 일어나지 않는다 */
		if (m_Thread.get_id() == std::this_thread::get_id())
			m_Thread.detach();
		else
			m_Thread.join();
	}

	/* ---------- 수신 스레드 ---------- */
	void CSession::Receive_Loop(SOCKET Socket, CMessageQueue<SERVER_EVENT>* pEvents)
	{
		char Buffer[4096];

		while (true)
		{
			const int iReceived = recv(Socket, Buffer, sizeof(Buffer), 0);
			if (iReceived <= 0)
				break;			/* 0 = 상대가 정상 종료, 음수 = 끊김 또는 로직 스레드가 Close함 */

			m_Assembler.Append(Buffer, static_cast<size_t>(iReceived));

			SERVER_EVENT Event;
			while (m_Assembler.Pop(Event.Packet))
			{
				Event.eType = SERVER_EVENT::TYPE::PACKET;
				Event.pSession = shared_from_this();
				pEvents->Push(std::move(Event));
				Event = SERVER_EVENT{};
			}

			if (m_Assembler.Is_Broken())
				break;			/* 크기가 말이 안 되는 머리 = 잘못된 상대 → 끊는다 */
		}

		/* 마지막으로 "끊겼다"를 알리고 스레드 끝. 정리(목록에서 빼기·소켓 닫기)는 로직 스레드가 한다 */
		SERVER_EVENT Event;
		Event.eType = SERVER_EVENT::TYPE::DISCONNECTED;
		Event.pSession = shared_from_this();
		pEvents->Push(std::move(Event));
	}
}
