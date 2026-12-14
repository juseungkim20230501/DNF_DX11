#include "Server.h"

/* 던파 모작 파티 서버 (콘솔)
   실행: Server.exe [포트] [받을 주소]   (기본 7777, 127.0.0.1)
         다른 PC에서 접속하게 하려면 Server.exe 7777 0.0.0.0 (Windows 방화벽 허용 필요)
   종료: Ctrl+C 또는 창 닫기

   메인 스레드는 1초마다 통계만 출력한다. 실제 일은 CServer 안의 스레드들이 한다 */

static std::atomic<bool> g_isQuit = false;

/* Ctrl+C·창 닫기는 운영체제가 "별도 스레드"에서 이 함수를 부른다 → 여기서는 플래그만 세우고(atomic),
   정리는 메인 스레드가 한다 (다른 스레드에서 서버를 직접 멈추면 메인 스레드와 동시에 만지게 됨) */
static BOOL WINAPI On_ConsoleCtrl(DWORD dwType)
{
	g_isQuit = true;
	if (dwType == CTRL_CLOSE_EVENT)
		Sleep(2000);		/* 창 닫기는 핸들러가 돌아오면 바로 프로세스가 끝나므로, 메인 스레드가 정리할 시간을 준다 */
	return TRUE;
}

int main(int argc, char* argv[])
{
	SetConsoleOutputCP(CP_UTF8);
	setvbuf(stdout, nullptr, _IONBF, 0);		/* 로그를 파일로 돌려도 바로바로 기록되게 */
	SetConsoleTitleW(L"DNF Server");

	uint16_t iPort = Client::DEFAULT_PORT;
	if (argc > 1)
		iPort = static_cast<uint16_t>(atoi(argv[1]));
	const std::string strBindIP = argc > 2 ? argv[2] : "127.0.0.1";

	auto pServer = Server::CServer::Create(iPort, strBindIP);
	if (!pServer)
	{
		Server::Log("서버를 시작하지 못했습니다. 아무 키나 누르면 닫힙니다");
		getchar();
		return 1;
	}

	SetConsoleCtrlHandler(On_ConsoleCtrl, TRUE);
	Server::Log("Ctrl+C로 종료");

	Server::CServer::STATS Last = pServer->Get_Stats();
	while (!g_isQuit)
	{
		std::this_thread::sleep_for(std::chrono::seconds(1));

		/* 통신이 있을 때만 초당 패킷 수 출력 */
		const auto Now = pServer->Get_Stats();
		const uint64_t iIn = Now.iPacketsIn - Last.iPacketsIn;
		const uint64_t iOut = Now.iPacketsOut - Last.iPacketsOut;
		if (iIn || iOut)
			Server::Log("통계   인원 %u명 / 연결 %u개 / 받음 %llu개/초 / 보냄 %llu개/초", Now.iNumPlayers, Now.iNumSessions, iIn, iOut);
		Last = Now;
	}

	pServer->Stop();
	pServer.reset();
	return 0;
}
