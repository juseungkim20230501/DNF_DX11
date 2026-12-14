#pragma once

/* 던파 모작 패킷 정의 (서버·클라 공용. 서버는 include 경로로 이 파일을 같이 씀)
   DirectX·Client_Defines를 include하지 않는다 → 서버가 게임 코드 없이 쓸 수 있게.

   규칙
   - 모든 패킷은 PACKET_HEADER로 시작하는 고정 크기 구조체. 받는 쪽은 NET_PACKET::As<T>()로 크기를 확인하고 본다
   - #pragma pack(1): 구조체 안에 빈 바이트가 끼지 않게 → 서버·클라가 같은 바이트 배치
   - 문자열은 고정 길이 char 배열(끝은 항상 0). 포인터·std::string은 넣지 않는다(주소는 다른 프로그램에서 의미 없음)
   - 패킷 모양을 바꾸면 PROTOCOL_VERSION을 올린다 → 버전이 다른 클라는 서버가 받지 않음 */

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string>
#include "PacketAssembler.h"		/* Engine: PACKET_HEADER, NET_PACKET */

namespace Client
{
	using Engine::PACKET_HEADER;
	using Engine::NET_PACKET;

	constexpr uint16_t PROTOCOL_VERSION = 5;		/* 2: STATE, 3: ACTION, 4: 몬스터 동기화 (STATE에 레벨 체류 시간, MONSTER_STATE, HIT), 5: STATE에 플래그(맞을 수 있음) */
	constexpr uint16_t DEFAULT_PORT = 7777;
	constexpr uint32_t MAX_PARTY = 4;			/* 한 서버 최대 인원 (목표는 2명, 여유로 4) */
	constexpr uint32_t JOB_NAME_LEN = 16;
	constexpr uint32_t CLIP_NAME_LEN = 24;

	/* 이름: C_ = 클라 → 서버, S_ = 서버 → 클라 */
	enum class PACKET_TYPE : uint16_t
	{
		C_HELLO = 1,		/* 접속 직후 자기소개 */
		S_WELCOME,			/* HELLO 응답: 내 ID + 이미 있는 사람들 */
		S_REJECT,			/* 받지 않음(버전 다름·인원 초과) → 서버가 곧 연결을 끊음 */
		S_JOIN,				/* 다른 사람이 들어옴 */
		S_LEAVE,			/* 다른 사람이 나감 */

		/* ---- 여기부터 릴레이 패킷: 클라가 보내면 서버가 보낸 사람 빼고 전달 ----
		   모양 규칙: 머리 바로 뒤에 uint16 보낸 사람 ID(RELAY_HEADER). 클라는 0으로 보내고 서버가 진짜 ID로 덮어쓴다
		   → 다른 사람인 척 보낼 수 없다 */
		STATE = 100,		/* 내 위치·방향·애니메이션 (초당 20번) */
		ACTION,				/* 동작 시작 (평타·스킬·백스텝 등, 시작하는 순간 한 번) */
		MONSTER_STATE,		/* 방장 → 모두: 그 레벨 몬스터 전부의 상태 (초당 20번, 길이가 몬스터 수에 따라 다름) */
		HIT,				/* 방장이 아닌 사람 → 방장: 내가 몬스터를 때렸다 (방장만 적용) */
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

	/* 릴레이 패킷 공통 앞부분 */
	typedef struct tagRelayHeader
	{
		PACKET_HEADER	Header;
		uint16_t		iSenderID = 0;		/* 서버가 채움 */
	} RELAY_HEADER;

	/* 위치 상태 (52바이트 × 초당 20번 ≈ 1KB/초)
	   받는 쪽은 이 값들을 시각과 함께 쌓아 두고 0.1초 늦게, 두 값 사이를 채워(보간) 그린다 */
	typedef struct tagPktState
	{
		RELAY_HEADER	Relay;
		uint32_t		iTimeMs = 0;		/* 보낸 쪽 시계(ms). 받는 쪽이 스냅숏 사이 간격을 정확히 알기 위해 (받은 시각은 프레임 단위로 뭉쳐서 부정확) */
		uint8_t			iLevel = 0;			/* 어느 레벨에 있나 (LEVEL 값). 다른 레벨이면 안 그린다 */
		int8_t			iDir = 1;			/* 1 오른쪽, -1 왼쪽 */
		uint8_t			iFlags = 0;			/* STATE_FLAG_* */
		float			fX = 0.f, fY = 0.f, fZ = 0.f;	/* x 좌우, y 깊이, z 높이 */
		float			fClipTime = 0.f;	/* 클립 시작부터 흐른 시간 → 받는 쪽이 같은 프레임으로 맞춤 */
		uint32_t		iLevelTimeMs = 0;	/* 이 레벨에 들어온 지 지난 시간(ms) → 가장 오래 있던 사람이 몬스터 방장 */
		char			szClip[CLIP_NAME_LEN] = {};
	} PKT_STATE;

	/* 동작 시작 이벤트 (36바이트, 동작을 시작할 때만)
	   받는 쪽은 위치와 같은 0.1초 지연 시점에 원격 캐릭터에 그 동작을 건다
	   → 동작 데이터의 이펙트·투사체·버프·슈퍼아머 외곽선이 그대로 나온다 (판정·데미지는 안 함) */
	typedef struct tagPktAction
	{
		RELAY_HEADER	Relay;
		uint32_t		iTimeMs = 0;		/* 보낸 쪽 시계(ms). STATE와 같은 시계 */
		uint8_t			iLevel = 0;
		uint8_t			iFlags = 0;			/* ACTION_FLAG_* */
		char			szAction[CLIP_NAME_LEN] = {};	/* 동작 이름 (actions.json 키) */
	} PKT_ACTION;

	/* 몬스터 하나의 상태 (64바이트). 방장이 계산한 결과 그대로 */
	constexpr size_t MONSTER_CLIP_LEN = 16;
	constexpr uint32_t MAX_NET_MONSTERS = 32;
	typedef struct tagNetMonster
	{
		uint8_t		iID = 0;			/* 레벨 데이터 "monsters" 안의 순서 (모든 클라가 같은 표로 만들므로 같은 몬스터 = 같은 번호) */
		int8_t		iDir = 1;
		uint8_t		iFlags = 0;			/* MONSTER_FLAG_* */
		uint8_t		iPad = 0;
		float		fX = 0.f, fY = 0.f, fZ = 0.f;
		float		fClipTime = 0.f;
		int32_t		iHP = 0;
		float		fFreeze = 0.f;		/* 남은 빙결 시간 (0 = 안 얼음) */
		float		fBlackout = 0.f;	/* 남은 검은 실루엣 시간 */
		char		szClip[MONSTER_CLIP_LEN] = {};
		char		szFreezeEffect[MONSTER_CLIP_LEN] = {};	/* 얼음 이펙트 이름 (iw_freeze → _back/_front/_break) */
	} NET_MONSTER;
	constexpr uint8_t MONSTER_FLAG_HITTABLE = 0x01;		/* 맞을 수 있음 (기상 무적·죽음이면 꺼짐) */

	/* 몬스터 상태 패킷 머리. 뒤에 NET_MONSTER가 iCount개 붙는다 (가변 길이 → 받을 때 크기 = 머리 + iCount × 64 확인) */
	typedef struct tagPktMonsterState
	{
		RELAY_HEADER	Relay;
		uint32_t		iTimeMs = 0;
		uint8_t			iLevel = 0;
		uint8_t			iCount = 0;			/* 살아 있는(아직 안 사라진) 몬스터 수. 목록에 없는 번호 = 사라짐 */
	} PKT_MONSTER_STATE;

	/* 몬스터 때림 (36바이트). 판정은 때린 사람 화면 기준 → 방장은 위치를 다시 검사하지 않고 그대로 적용한다 */
	typedef struct tagPktHit
	{
		RELAY_HEADER	Relay;
		uint8_t			iLevel = 0;
		uint8_t			iMonsterID = 0;
		uint8_t			iHit = 0;			/* 동작 안 hit 번호 */
		uint8_t			iFlags = 0;			/* HIT_FLAG_* */
		int8_t			iDir = 1;			/* 넉백 방향 */
		uint8_t			iPad = 0;
		char			szAction[CLIP_NAME_LEN] = {};	/* 동작 또는 투사체 이름 → 방장이 때린 사람의 동작 표에서 hit 데이터를 찾는다 */
	} PKT_HIT;
#pragma pack(pop)

	constexpr uint8_t HIT_FLAG_PROJECTILE = 0x01;

	constexpr uint8_t ACTION_FLAG_CANCEL = 0x01;
	constexpr uint8_t STATE_FLAG_HITTABLE = 0x01;	/* 맞을 수 있음. 죽었거나 기상 무적이면 꺼짐 → 방장의 몬스터가 노리지 않는다 */	/* 하던 동작을 끊고 시작 (받는 쪽도 캔슬 잔상을 그림) */

	/* 머리(크기·종류)를 채운 빈 패킷을 만든다. 예: auto Pkt = Make_Packet<PKT_C_HELLO>(PACKET_TYPE::C_HELLO); */
	template<typename T>
	T Make_Packet(PACKET_TYPE eType)
	{
		static_assert(sizeof(T) >= sizeof(PACKET_HEADER), "packet must start with PACKET_HEADER");
		T Packet{};
		/* 모든 패킷은 맨 앞이 머리(일반 패킷은 Header, 릴레이 패킷은 Relay.Header)라서 이름 대신 맨 앞 4바이트에 쓴다 */
		const PACKET_HEADER Header = { static_cast<uint16_t>(sizeof(T)), static_cast<uint16_t>(eType) };
		std::memcpy(&Packet, &Header, sizeof(Header));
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
	static_assert(sizeof(RELAY_HEADER) == 6, "relay header must be 6 bytes");
	static_assert(sizeof(PKT_STATE) == 57, "state packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_ACTION) == 36, "action packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(NET_MONSTER) == 64, "monster entry size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_MONSTER_STATE) == 12, "monster state header size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_HIT) == 36, "hit packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_MONSTER_STATE) + MAX_NET_MONSTERS * sizeof(NET_MONSTER) <= Engine::MAX_PACKET_SIZE, "monster state packet too big");
}
