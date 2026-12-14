#include "NetSync.h"
#include "GameInstance.h"

#include <fstream>
#include <cstdarg>

#undef new
#include "nlohmann/json.hpp"
#ifdef USE_IMGUI
#include "imgui.h"
#endif
#ifdef _DEBUG
#define new DBG_NEW
#endif

void CNetSync::Initialize()
{
	/* {"auto_connect": true, "ip": "127.0.0.1", "port": 7777}. 파일이 없으면 기본값 */
	ifstream File("../Resources/Data/net.json");
	if (File.is_open())
	{
		nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
		if (!Json.is_discarded())
		{
			m_isAutoConnect = Json.value("auto_connect", m_isAutoConnect);
			m_strIP = Json.value("ip", m_strIP);
			m_iPort = Json.value("port", m_iPort);
		}
	}

	if (m_isAutoConnect)
		Connect();
}

void CNetSync::Connect()
{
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
	m_ePrevState = CNetClient::STATE::IDLE;
}

void CNetSync::Update()
{
	CGameInstance& GameInstance = CGameInstance::Get();

	/* 연결 상태는 수신 스레드가 바꾼다 → 매 프레임 지난 값과 비교해서 바뀐 순간만 처리 */
	const CNetClient::STATE eState = GameInstance.Get_NetState();
	if (eState != m_ePrevState)
	{
		m_ePrevState = eState;
		On_StateChanged(eState);
	}

	m_Received.clear();
	GameInstance.Net_PopPackets(m_Received);
	for (auto& Packet : m_Received)
		Handle_Packet(Packet);
}

void CNetSync::On_StateChanged(CNetClient::STATE eState)
{
	switch (eState)
	{
	case CNetClient::STATE::CONNECTED:
	{
		/* 연결되면 바로 자기소개. 서버는 HELLO를 받기 전에는 이 연결의 게임 패킷을 무시한다 */
		Add_Log("연결됨 → HELLO 보냄");
		auto Hello = Make_Packet<PKT_C_HELLO>(PACKET_TYPE::C_HELLO);
		Copy_Name(Hello.szJob, sizeof(Hello.szJob), m_strJob.c_str());
		CGameInstance::Get().Net_Send(&Hello, sizeof(Hello));
		break;
	}
	case CNetClient::STATE::CONNECT_FAILED:
		Add_Log("서버 없음 → 오프라인으로 진행");
		break;
	case CNetClient::STATE::DISCONNECTED:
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
			const uint32_t iNum = min<uint32_t>(pWelcome->iNumOthers, MAX_PARTY);
			for (uint32_t i = 0; i < iNum; ++i)
				m_Members.push_back({ pWelcome->Others[i].iID, Read_Name(pWelcome->Others[i].szJob, JOB_NAME_LEN) });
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
			MEMBER Member = { pJoin->Member.iID, Read_Name(pJoin->Member.szJob, JOB_NAME_LEN) };
			Add_Log("#%u %s 들어옴", Member.iID, Member.strJob.c_str());
			m_Members.push_back(Member);
		}
		break;

	case PACKET_TYPE::S_LEAVE:
		if (const PKT_S_LEAVE* pLeave = Packet.As<PKT_S_LEAVE>())
		{
			const uint16_t iID = pLeave->iID;
			m_Members.erase(remove_if(m_Members.begin(), m_Members.end(), [iID](const MEMBER& Member) { return Member.iID == iID; }), m_Members.end());
			Add_Log("#%u 나감", iID);
		}
		break;

	default:
		/* 3단계부터: 게임 패킷(위치 등)은 레벨로 넘긴다. 지금은 버림 */
		break;
	}
}

void CNetSync::Reset_Party()
{
	m_iMyID = 0;
	m_Members.clear();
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
	const CNetClient::STATE eState = CGameInstance::Get().Get_NetState();
	ImGui::Text("%s:%u  %s", m_strIP.c_str(), m_iPort, s_StateNames[ETOUI(eState)]);

	if (Is_Online())
	{
		ImGui::TextColored(ImVec4(0.4f, 1.f, 0.4f, 1.f), "Me #%u %s", m_iMyID, m_strJob.c_str());
		for (auto& Member : m_Members)
			ImGui::Text("   #%u %s", Member.iID, Member.strJob.c_str());
	}
	else
		ImGui::TextDisabled("offline");

	if (eState == CNetClient::STATE::CONNECTED || eState == CNetClient::STATE::CONNECTING)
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
