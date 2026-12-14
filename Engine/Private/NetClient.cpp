#include "SocketUtil.h"		/* winsock2.h는 windows.h보다 먼저 */
#include <chrono>
#include "NetClient.h"

CNetClient::CNetClient()
{
}

CNetClient::~CNetClient()
{
	Disconnect();

	if (m_isWSAReady)
		WSACleanup();
}

HRESULT CNetClient::Connect(const string& strIP, uint16_t iPort, uint32_t iTimeoutMs)
{
	Disconnect();

	SOCKET Socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (Socket == INVALID_SOCKET)
		return E_FAIL;

	Net_SetNoDelay(Socket);

	m_Socket = static_cast<uintptr_t>(Socket);
	m_isStopping = false;
	m_eState = STATE::CONNECTING;

	/* 소켓 값은 인자로 복사해 넘긴다. 수신 스레드는 멤버 m_Socket을 읽지 않는다(Disconnect가 메인 스레드에서 바꾸므로) */
	m_Thread = thread(&CNetClient::Thread_Main, this, Socket, strIP, iPort, iTimeoutMs);
	return S_OK;
}

void CNetClient::Disconnect()
{
	/* 종료 순서
	   1) m_isStopping = true: 수신 스레드가 다음 반복에서 스스로 그만두게 한다
	   2) shutdown(SD_SEND): 상대에게 "더 보낼 것 없음"(FIN)을 먼저 보낸다 → 상대 recv가 0 = 정상 종료로 본다.
	      이것 없이 바로 closesocket하면, 기다리던 recv가 있는 소켓이라 연결이 강제 리셋되어 상대는 오류 10054를 받는다(테스트로 확인)
	   3) closesocket: 수신 스레드가 recv(또는 접속 대기 select)에서 멈춰 있으면 에러로 바로 깨어난다
	      주의: Windows에서는 shutdown만으로는 다른 스레드의 막힌 recv가 깨어나지 않는다(SD_RECEIVE·SD_SEND·SD_BOTH 모두 테스트로 확인)
	   4) join: 스레드가 완전히 끝날 때까지 기다린다. 그 뒤에 조립기·큐를 정리한다
	   소켓 번호 재사용 걱정: 닫힌 번호를 OS가 새 소켓에 다시 줄 수 있지만, 이 프로그램에서 소켓을 만드는 건 메인 스레드뿐이고
	   메인 스레드는 join에서 기다리는 중이라 그 사이에 새 소켓이 생기지 않는다. 수신 스레드는 에러를 받으면 다시 recv하지 않는다 */
	m_isStopping = true;

	if (m_Socket != static_cast<uintptr_t>(INVALID_SOCKET))
	{
		if (m_eState == STATE::CONNECTED)
			shutdown(static_cast<SOCKET>(m_Socket), SD_SEND);
		closesocket(static_cast<SOCKET>(m_Socket));
		m_Socket = static_cast<uintptr_t>(INVALID_SOCKET);
	}

	if (m_Thread.joinable())
		m_Thread.join();

	m_Assembler.Reset();
	m_Queue.Clear();
	m_eState = STATE::IDLE;
}

bool_t CNetClient::Send(const void* pPacket, uint32_t iSize)
{
	if (!Is_Connected() || iSize < sizeof(PACKET_HEADER) || iSize > MAX_PACKET_SIZE)
		return false;

	return Net_SendAll(static_cast<SOCKET>(m_Socket), static_cast<const char*>(pPacket), static_cast<int>(iSize));
}

/* ---------- 아래는 수신 스레드에서만 실행 ---------- */

void CNetClient::Thread_Main(uintptr_t Socket, string strIP, uint16_t iPort, uint32_t iTimeoutMs)
{
	if (!Thread_Connect(Socket, strIP, iPort, iTimeoutMs))
	{
		m_eState = STATE::CONNECT_FAILED;
		return;
	}

	m_eState = STATE::CONNECTED;
	Thread_Receive(Socket);
	m_eState = STATE::DISCONNECTED;
}

bool_t CNetClient::Thread_Connect(uintptr_t Socket, const string& strIP, uint16_t iPort, uint32_t iTimeoutMs)
{
	SOCKADDR_IN Addr = {};
	Addr.sin_family = AF_INET;
	Addr.sin_port = htons(iPort);					/* 포트 번호를 네트워크 바이트 순서(빅 엔디언)로 */
	if (inet_pton(AF_INET, strIP.c_str(), &Addr.sin_addr) != 1)
		return false;

	/* 논블로킹 connect: 바로 돌아오고, 결과는 select로 기다린다.
	   블로킹 connect는 서버가 없을 때 1~2초 멈춰 있고 중간에 그만둘 방법이 없어서,
	   0.1초씩 끊어 기다리며 Disconnect 요청(m_isStopping)을 확인한다 */
	u_long isNonBlocking = 1;
	ioctlsocket(Socket, FIONBIO, &isNonBlocking);

	if (connect(Socket, reinterpret_cast<SOCKADDR*>(&Addr), sizeof(Addr)) == SOCKET_ERROR
		&& WSAGetLastError() != WSAEWOULDBLOCK)
		return false;

	const auto Start = chrono::steady_clock::now();
	bool_t isConnected = false;

	while (!m_isStopping)
	{
		fd_set WriteSet, ErrorSet;
		FD_ZERO(&WriteSet);
		FD_ZERO(&ErrorSet);
		FD_SET(Socket, &WriteSet);			/* 접속 성공 = 쓰기 가능 */
		FD_SET(Socket, &ErrorSet);			/* 접속 실패(거절) = 예외 */

		timeval Wait = { 0, 100 * 1000 };	/* 0.1초 */
		const int iReady = select(0, nullptr, &WriteSet, &ErrorSet, &Wait);
		if (iReady == SOCKET_ERROR || FD_ISSET(Socket, &ErrorSet))
			break;

		if (FD_ISSET(Socket, &WriteSet))
		{
			int iError = 0;
			int iLen = sizeof(iError);
			getsockopt(Socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&iError), &iLen);
			isConnected = (iError == 0);
			break;
		}

		const auto Elapsed = chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - Start).count();
		if (Elapsed >= static_cast<long long>(iTimeoutMs))
			break;
	}

	if (!isConnected)
		return false;

	/* 접속 후에는 블로킹으로 되돌린다. 수신 스레드는 recv에서 기다리는 것이 할 일이라 블로킹이 단순하다 */
	isNonBlocking = 0;
	ioctlsocket(Socket, FIONBIO, &isNonBlocking);
	return true;
}

void CNetClient::Thread_Receive(uintptr_t Socket)
{
	char Buffer[4096];

	while (!m_isStopping)
	{
		/* 데이터가 올 때까지 여기서 멈춤. 반환값: > 0 받은 바이트 수 / 0 상대가 정상 종료 / SOCKET_ERROR 끊김·Disconnect의 closesocket */
		const int iReceived = recv(Socket, Buffer, sizeof(Buffer), 0);
		if (iReceived <= 0)
			break;

		/* 받은 조각을 붙이고, 완성된 패킷이 있는 만큼 전부 큐로 (한 번에 0개일 수도, 여러 개일 수도 있다) */
		m_Assembler.Append(Buffer, static_cast<size_t>(iReceived));

		NET_PACKET Packet;
		while (m_Assembler.Pop(Packet))
			m_Queue.Push(std::move(Packet));

		if (m_Assembler.Is_Broken())
			break;							/* 크기가 말이 안 되는 머리 → 더 받아도 해석 불가, 연결 종료 */
	}
}

unique_ptr<CNetClient> CNetClient::Create()
{
	auto pInstance = unique_ptr<CNetClient>(new CNetClient());

	WSADATA WsaData;
	if (WSAStartup(MAKEWORD(2, 2), &WsaData) != 0)
		return nullptr;
	pInstance->m_isWSAReady = true;			/* WSAStartup/Cleanup은 내부에서 횟수를 세므로 객체마다 한 쌍이면 됨 */

	return pInstance;
}
