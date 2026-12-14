#pragma once

#include "Engine_Defines.h"
#include "MessageQueue.h"
#include "PacketAssembler.h"

NS_BEGIN(Engine)

/* TCP 클라이언트 연결 하나 (게임 쪽에서 씀. 서버는 이 클래스를 쓰지 않고 공용 헤더만 씀)

   스레드 두 개가 나눠 맡는다:
   - 메인 스레드(게임 루프): Connect / Disconnect / Send / Pop_Packets / Get_State
   - 수신 스레드(이 클래스가 만듦): 접속 시도 → recv → 패킷 조립 → 큐에 Push

   왜 수신을 따로 스레드로 하나:
   - recv는 데이터가 올 때까지 그 자리에서 멈춘다(블로킹). 게임 루프에서 부르면 패킷이 안 오는 동안 화면이 멈춘다.
   - 접속(connect)도 서버가 없으면 응답이 올 때까지 1~2초 걸린다 → 이것도 수신 스레드에서 한다.

   두 스레드가 같이 만지는 것과 보호 방법:
   - 받은 패킷 큐: CMessageQueue(mutex)
   - 연결 상태: atomic (한 값을 읽고 쓰기만 하므로 락 대신 atomic으로 충분)
   - 조립기: 수신 스레드만 씀 → 보호 불필요 (Disconnect의 Reset은 스레드가 끝난 뒤)
   - 소켓 값: 스레드를 만들 때 인자로 복사해 넘긴다. 스레드는 멤버 m_Socket을 읽지 않음 → 경합 없음
   - 종료 요청: atomic 플래그 + closesocket(막힌 recv를 깨움) → join
   - send: 메인 스레드에서만 부른다고 정함 → 송신 락 불필요 (recv와 send는 한 소켓에서 동시에 해도 됨) */
class ENGINE_DLL CNetClient final
{
public:
	enum class STATE : uint8_t
	{
		IDLE,				/* 연결 안 함 */
		CONNECTING,			/* 수신 스레드가 접속 시도 중 */
		CONNECTED,
		CONNECT_FAILED,		/* 서버 없음·시간 초과 → 오프라인으로 계속 */
		DISCONNECTED,		/* 연결됐다가 끊김(서버 종료 등) */
	};

private:
	CNetClient();

public:
	~CNetClient();

public:
	/* 접속 시작 (바로 돌아옴). 결과는 Get_State로 확인. 이미 연결돼 있으면 먼저 끊는다 */
	HRESULT Connect(const string& strIP, uint16_t iPort, uint32_t iTimeoutMs = 3000);

	/* 끊고 수신 스레드가 끝날 때까지 기다린다. 끝나면 IDLE */
	void Disconnect();

	/* 머리(PACKET_HEADER)까지 채운 패킷을 그대로 보낸다. 메인 스레드 전용. 연결 안 됐으면 false */
	bool_t Send(const void* pPacket, uint32_t iSize);

	/* 수신 스레드가 조립해 둔 패킷을 전부 꺼낸다 (Out 뒤에 붙임, 받은 순서) */
	void Pop_Packets(vector<NET_PACKET>& Out) { m_Queue.Pop_All(Out); }

	STATE Get_State() const { return m_eState.load(); }
	bool_t Is_Connected() const { return m_eState.load() == STATE::CONNECTED; }

private:
	/* 수신 스레드 함수들. 소켓은 인자로 받은 값만 쓴다 (uintptr_t = SOCKET) */
	void Thread_Main(uintptr_t Socket, string strIP, uint16_t iPort, uint32_t iTimeoutMs);
	bool_t Thread_Connect(uintptr_t Socket, const string& strIP, uint16_t iPort, uint32_t iTimeoutMs);
	void Thread_Receive(uintptr_t Socket);

private:
	bool_t						m_isWSAReady = false;
	uintptr_t					m_Socket = ~uintptr_t(0);		/* SOCKET (공개 헤더에 winsock2.h를 넣지 않으려고 정수로 보관) */
	thread						m_Thread;
	atomic<STATE>				m_eState = STATE::IDLE;
	atomic<bool_t>				m_isStopping = false;			/* Disconnect가 요청함 → 접속 시도 중이면 그만둠 */
	CPacketAssembler			m_Assembler;
	CMessageQueue<NET_PACKET>	m_Queue;

public:
	static unique_ptr<CNetClient> Create();
};

NS_END
