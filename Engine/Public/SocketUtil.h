#ifndef SocketUtil_h__
#define SocketUtil_h__

/* Winsock 공용 도우미 (헤더 전용, 서버·클라 공용)
   주의: <windows.h>보다 먼저 include해야 한다. windows.h는 옛 winsock.h를 끌어오는데,
   winsock2.h가 먼저 들어와 있으면 그걸 건너뛴다(둘 다 들어오면 재정의 오류).
   그래서 이 헤더는 .cpp 파일 맨 위에서만 include하고, 공개 헤더(NetClient.h 등)에는 넣지 않는다. */

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

namespace Engine
{
	/* send는 요청한 바이트를 "일부만" 보내고 돌아올 수 있다(커널 송신 버퍼가 꽉 찬 경우 등).
	   다 보낼 때까지 남은 부분을 반복해서 보낸다. 실패(연결 끊김)면 false */
	inline bool Net_SendAll(SOCKET Socket, const char* pData, int iSize)
	{
		int iSent = 0;
		while (iSent < iSize)
		{
			const int iResult = send(Socket, pData + iSent, iSize - iSent, 0);
			if (iResult == SOCKET_ERROR || iResult == 0)
				return false;
			iSent += iResult;
		}
		return true;
	}

	/* Nagle 알고리즘 끄기. 켜져 있으면 작은 패킷을 모아서 보내려고 최대 수십 ms 기다린다
	   → 게임처럼 작은 패킷을 자주 보내는 경우 지연이 생기므로 끈다 */
	inline void Net_SetNoDelay(SOCKET Socket)
	{
		BOOL isOn = TRUE;
		setsockopt(Socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&isOn), sizeof(isOn));
	}
}

#endif // SocketUtil_h__
