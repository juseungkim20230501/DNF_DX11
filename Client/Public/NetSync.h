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
   3단계부터: 위치 상태 등 게임 패킷을 레벨(원격 플레이어)에 넘긴다 */
class CNetSync final
{
	DECLARE_SINGLETON(CNetSync)

public:
	typedef struct tagMember
	{
		uint16_t	iID = 0;
		string		strJob;
	} MEMBER;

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

#ifdef USE_IMGUI
	void Render_ImGui();
#endif

private:
	void On_StateChanged(CNetClient::STATE eState);
	void Handle_Packet(const NET_PACKET& Packet);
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
};

NS_END
