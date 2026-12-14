#ifndef PacketAssembler_h__
#define PacketAssembler_h__

/* 패킷 조립기 (헤더 전용, DirectX 의존 없음 → 서버·클라 공용)

   왜 필요한가:
   - TCP는 "바이트가 순서대로, 빠짐없이 도착한다"만 보장하고 "어디까지가 한 메시지인지"는 모른다(스트림).
     보내는 쪽이 send를 3번 했어도 받는 쪽 recv 한 번에 3개가 붙어 오거나, 1개가 반으로 잘려 두 번에 나눠 올 수 있다.
   - 그래서 모든 패킷 앞에 [전체 크기][종류] 머리(4바이트)를 붙이고, 받은 바이트를 버퍼에 모아 두었다가
     "머리에 적힌 크기만큼 다 모였을 때만" 한 개를 잘라 낸다. 모자라면 다음 recv를 기다린다.

   패킷 모양: [uint16 크기(머리 포함)][uint16 종류][내용 ...]
   - 내용은 Client가 정하는 고정 크기 구조체. 이 파일은 종류 번호의 뜻을 모른다(범용).

   스레드: 한 조립기는 한 스레드(그 연결의 수신 스레드)만 쓴다 → 락 없음. */

#include <cstdint>
#include <cstring>
#include <vector>

namespace Engine
{
#pragma pack(push, 1)		/* 구조체 사이에 빈 바이트(패딩)를 넣지 않는다 → 보내는 쪽과 받는 쪽의 바이트 배치가 항상 같음 */
	typedef struct tagPacketHeader
	{
		uint16_t iSize;		/* 머리 포함 전체 바이트 수 */
		uint16_t iType;		/* 패킷 종류 (Client가 정의) */
	} PACKET_HEADER;
#pragma pack(pop)

	/* 이보다 큰 크기가 적혀 있으면 데이터가 깨졌거나 잘못된 상대 → 연결을 끊는다.
	   (안 막으면 크기 60000짜리 가짜 머리 하나로 버퍼가 계속 커지기만 함) */
	constexpr uint16_t MAX_PACKET_SIZE = 4096;

	/* 조립이 끝난 패킷 하나. Bytes = 머리까지 포함한 원본 그대로 */
	typedef struct tagNetPacket
	{
		uint16_t			iType = 0;
		std::vector<char>	Bytes;

		/* 받은 바이트를 Client 패킷 구조체로 본다. 크기가 다르면(버전 차이·깨짐) nullptr */
		template<typename T>
		const T* As() const
		{
			return Bytes.size() == sizeof(T) ? reinterpret_cast<const T*>(Bytes.data()) : nullptr;
		}
	} NET_PACKET;

	class CPacketAssembler final
	{
	public:
		/* recv로 받은 바이트를 뒤에 붙인다 */
		void Append(const char* pData, size_t iSize)
		{
			/* 앞에서 이미 꺼내 간 부분을 지운다. 패킷마다 지우지 않고 recv 한 번에 한 번만 → 복사 횟수 줄임 */
			if (m_iRead > 0)
			{
				m_Buffer.erase(m_Buffer.begin(), m_Buffer.begin() + m_iRead);
				m_iRead = 0;
			}
			m_Buffer.insert(m_Buffer.end(), pData, pData + iSize);
		}

		/* 완성된 패킷이 있으면 하나 꺼내고 true. 모자라거나 깨졌으면 false (깨짐은 Is_Broken으로 구분) */
		bool Pop(NET_PACKET& Out)
		{
			if (m_isBroken)
				return false;

			const size_t iRemain = m_Buffer.size() - m_iRead;
			if (iRemain < sizeof(PACKET_HEADER))
				return false;										/* 머리도 아직 다 안 옴 */

			PACKET_HEADER Header;
			std::memcpy(&Header, m_Buffer.data() + m_iRead, sizeof(Header));	/* 정렬 안 된 위치일 수 있어 memcpy로 읽음 */

			if (Header.iSize < sizeof(PACKET_HEADER) || Header.iSize > MAX_PACKET_SIZE)
			{
				m_isBroken = true;									/* 크기가 말이 안 됨 → 이후 바이트도 믿을 수 없다 */
				return false;
			}

			if (iRemain < Header.iSize)
				return false;										/* 내용이 아직 덜 옴 → 다음 recv 기다림 */

			const char* pBegin = m_Buffer.data() + m_iRead;
			Out.iType = Header.iType;
			Out.Bytes.assign(pBegin, pBegin + Header.iSize);
			m_iRead += Header.iSize;
			return true;
		}

		bool Is_Broken() const { return m_isBroken; }

		void Reset()
		{
			m_Buffer.clear();
			m_iRead = 0;
			m_isBroken = false;
		}

	private:
		std::vector<char>	m_Buffer;		/* 받았지만 아직 패킷으로 못 꺼낸 바이트 (m_iRead 앞은 이미 꺼낸 것) */
		size_t				m_iRead = 0;
		bool				m_isBroken = false;
	};
}

#endif // PacketAssembler_h__
