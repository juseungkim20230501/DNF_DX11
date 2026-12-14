#pragma once

/* 던파 모작 패킷 정의 (서버·클라 공용. 서버는 include 경로로 이 파일을 같이 씀)
   DirectX·Client_Defines를 include하지 않는다 → 서버가 게임 코드 없이 쓸 수 있게.

   규칙
   - 모든 패킷은 PACKET_HEADER로 시작하는 고정 크기 구조체. 받는 쪽은 NET_PACKET::As<T>()로 크기를 확인하고 본다
   - #pragma pack(1): 구조체 안에 빈 바이트가 끼지 않게 → 서버·클라가 같은 바이트 배치
   - 문자열은 고정 길이 char 배열(끝은 항상 0). 포인터·std::string은 넣지 않는다(주소는 다른 프로그램에서 의미 없음)
   - 패킷 모양을 바꾸면 PROTOCOL_VERSION을 올린다 → 버전이 다른 클라는 서버가 받지 않음 */

#include <cstdint>
#include <cstring>
#include <string>
#include "PacketAssembler.h"		/* Engine: PACKET_HEADER, NET_PACKET */

namespace Client
{
	using Engine::PACKET_HEADER;
	using Engine::NET_PACKET;

	constexpr uint16_t PROTOCOL_VERSION = 1;
	constexpr uint16_t DEFAULT_PORT = 7777;
	constexpr uint32_t MAX_PARTY = 4;			/* 한 서버 최대 인원 (목표는 2명, 여유로 4) */
	constexpr uint32_t JOB_NAME_LEN = 16;

	/* 이름: C_ = 클라 → 서버, S_ = 서버 → 클라 */
	enum class PACKET_TYPE : uint16_t
	{
		C_HELLO = 1,		/* 접속 직후 자기소개 */
		S_WELCOME,			/* HELLO 응답: 내 ID + 이미 있는 사람들 */
		S_REJECT,			/* 받지 않음(버전 다름·인원 초과) → 서버가 곧 연결을 끊음 */
		S_JOIN,				/* 다른 사람이 들어옴 */
		S_LEAVE,			/* 다른 사람이 나감 */
		END
	};

	enum class REJECT_REASON : uint8_t { VERSION, FULL };

#pragma pack(push, 1)
	typedef struct tagPartyMember
	{
		uint16_t	iID = 0;
		char		szJob[JOB_NAME_LEN] = {};
	} PARTY_MEMBER;

	typedef struct tagPktHello
	{
		PACKET_HEADER	Header;
		uint16_t		iVersion = PROTOCOL_VERSION;
		char			szJob[JOB_NAME_LEN] = {};
	} PKT_C_HELLO;

	typedef struct tagPktWelcome
	{
		PACKET_HEADER	Header;
		uint16_t		iMyID = 0;
		uint8_t			iNumOthers = 0;
		PARTY_MEMBER	Others[MAX_PARTY] = {};		/* 앞에서 iNumOthers개만 유효. 고정 크기라 조립·검사가 단순 */
	} PKT_S_WELCOME;

	typedef struct tagPktReject
	{
		PACKET_HEADER	Header;
		REJECT_REASON	eReason = REJECT_REASON::VERSION;
	} PKT_S_REJECT;

	typedef struct tagPktJoin
	{
		PACKET_HEADER	Header;
		PARTY_MEMBER	Member;
	} PKT_S_JOIN;

	typedef struct tagPktLeave
	{
		PACKET_HEADER	Header;
		uint16_t		iID = 0;
	} PKT_S_LEAVE;
#pragma pack(pop)

	/* 머리(크기·종류)를 채운 빈 패킷을 만든다. 예: auto Pkt = Make_Packet<PKT_C_HELLO>(PACKET_TYPE::C_HELLO); */
	template<typename T>
	T Make_Packet(PACKET_TYPE eType)
	{
		T Packet{};
		Packet.Header.iSize = static_cast<uint16_t>(sizeof(T));
		Packet.Header.iType = static_cast<uint16_t>(eType);
		return Packet;
	}

	/* 고정 길이 문자열 칸에 복사 (넘치면 자르고 끝은 항상 0) */
	inline void Copy_Name(char* pDst, size_t iDstSize, const char* pSrc)
	{
		strncpy_s(pDst, iDstSize, pSrc, _TRUNCATE);
	}

	/* 받은 고정 길이 문자열 읽기. 상대가 끝에 0을 안 넣었어도 칸 밖을 읽지 않는다 */
	inline std::string Read_Name(const char* pSrc, size_t iSrcSize)
	{
		return std::string(pSrc, strnlen(pSrc, iSrcSize));
	}

	static_assert(sizeof(PACKET_HEADER) == 4, "packet header must be 4 bytes");
}
