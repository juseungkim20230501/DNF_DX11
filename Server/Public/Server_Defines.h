#pragma once

/* 서버 공통 헤더. 게임 엔진(DirectX)을 쓰지 않고, Engine의 헤더 전용 네트워크 부품과 Client의 Packet.h만 쓴다.
   SocketUtil.h(winsock2)는 windows.h보다 먼저 들어가야 하므로 맨 위.
   주의: 여기서는 using namespace std를 쓰지 않는다 → 소켓 bind가 std::bind로 바뀌는 문제를 원천 차단 */

#include "SocketUtil.h"

#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
#include <memory>
#include <thread>
#include <atomic>
#include <chrono>
#include <optional>

#include "MessageQueue.h"
#include "PacketAssembler.h"
#include "Packet.h"

namespace Server
{
	using Engine::CMessageQueue;
	using Engine::CPacketAssembler;
	using Engine::NET_PACKET;
	using Engine::PACKET_HEADER;
	using Client::PARTY_RESULT;

	class CSession;

	/* 네트워크 스레드(접속 받기·수신) → 로직 스레드로 넘기는 일 */
	typedef struct tagServerEvent
	{
		enum class TYPE : uint8_t { CONNECTED, PACKET, DISCONNECTED };

		TYPE						eType = TYPE::PACKET;
		std::shared_ptr<CSession>	pSession;
		NET_PACKET					Packet;			/* PACKET일 때만 */
	} SERVER_EVENT;

	/* 콘솔 로그 (시:분:초.밀리초). printf 한 번은 CRT가 잠가서 여러 스레드가 동시에 불러도 줄이 섞이지 않는다 */
	inline std::atomic<bool> g_isLogEnabled = true;

	inline void Log(const char* pFormat, ...)
	{
		if (!g_isLogEnabled)
			return;

		SYSTEMTIME Time;
		GetLocalTime(&Time);
		char szLine[512];
		const int iHead = sprintf_s(szLine, "[%02d:%02d:%02d.%03d] ", Time.wHour, Time.wMinute, Time.wSecond, Time.wMilliseconds);

		va_list Args;
		va_start(Args, pFormat);
		vsnprintf(szLine + iHead, sizeof(szLine) - iHead, pFormat, Args);
		va_end(Args);

		printf("%s\n", szLine);
	}
}
