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

	constexpr uint16_t PROTOCOL_VERSION = 11;		/* 2: STATE, 3: ACTION, 4: 몬스터 동기화 (STATE에 레벨 체류 시간, MONSTER_STATE, HIT), 5: STATE에 플래그(맞을 수 있음), 6: 레벨 → 장소(레벨 + 인스턴스), 7: 이름·파티·던전 동시 입장, 8: STATE에 HP (파티원 HUD), DUNGEON_RESULT, 9: 장소에 던전 방 번호, ROOM_MOVE, 10: 한 방 몬스터 상한 32 → 48, 11: STATE에 버프 */
	constexpr uint16_t DEFAULT_PORT = 7777;
	constexpr uint32_t MAX_PLAYERS = 8;			/* 한 서버 최대 인원 */
	constexpr uint32_t MAX_PARTY = 4;			/* 파티 하나 최대 인원 (원작과 같음) */
	constexpr uint32_t JOB_NAME_LEN = 16;
	constexpr uint32_t PLAYER_NAME_LEN = 32;		/* UTF-8 (한글 한 글자 3바이트 → 10글자까지) */
	constexpr uint32_t LEVEL_FILE_LEN = 24;
	constexpr float PARTY_INVITE_TIME = 10.f;		/* 초대 유효 시간(초). 받은 쪽 창도 이 시간이 지나면 자동 거절 */
	constexpr uint32_t CLIP_NAME_LEN = 24;

	/* 이름: C_ = 클라 → 서버, S_ = 서버 → 클라 */
	enum class PACKET_TYPE : uint16_t
	{
		C_HELLO = 1,		/* 접속 직후 자기소개 */
		S_WELCOME,			/* HELLO 응답: 내 ID + 이미 있는 사람들 */
		S_REJECT,			/* 받지 않음(버전 다름·인원 초과) → 서버가 곧 연결을 끊음 */
		S_JOIN,				/* 다른 사람이 들어옴 */
		S_LEAVE,			/* 다른 사람이 나감 */

		/* 파티: 서버가 직접 처리 (상태를 서버 한 곳이 가져야 모두가 같은 답을 본다) */
		C_PARTY_INVITE,		/* 이 사람을 초대 */
		S_PARTY_INVITED,	/* 누가 나를 초대함 → 수락/거절 창 */
		C_PARTY_ANSWER,		/* 초대에 대한 답 */
		S_PARTY_RESULT,		/* 초대한 사람에게: 초대가 안 됨 (이유) */
		S_PARTY_UPDATE,		/* 파티원 전원에게: 지금 파티 (번호 0 = 파티 없음/해산) */
		C_PARTY_LEAVE,		/* 파티 탈퇴 */
		C_DUNGEON_ENTER,	/* 파티장(또는 혼자) → 서버: 이 던전으로 */
		S_DUNGEON_ENTER,	/* 서버 → 파티원 전원(보낸 사람 포함): 지금 이 던전으로 이동 */

		/* ---- 여기부터 릴레이 패킷: 클라가 보내면 서버가 보낸 사람 빼고 전달 ----
		   모양 규칙: 머리 바로 뒤에 uint16 보낸 사람 ID(RELAY_HEADER). 클라는 0으로 보내고 서버가 진짜 ID로 덮어쓴다
		   → 다른 사람인 척 보낼 수 없다 */
		STATE = 100,		/* 내 위치·방향·애니메이션 (초당 20번) */
		ACTION,				/* 동작 시작 (평타·스킬·백스텝 등, 시작하는 순간 한 번) */
		MONSTER_STATE,		/* 방장 → 모두: 그 레벨 몬스터 전부의 상태 (초당 20번, 길이가 몬스터 수에 따라 다름) */
		HIT,				/* 방장이 아닌 사람 → 방장: 내가 몬스터를 때렸다 (방장만 적용) */
		DUNGEON_RESULT,		/* 던전 클리어 순간 내 기록 (시간·준 데미지·히트·받은 데미지) → 결과창 파티원 줄 */
		ROOM_MOVE,			/* 몬스터 방장 → 같은 방 사람들: 파티원 전원이 게이트에 왔다, 다음 방으로 */
		END
	};

	enum class REJECT_REASON : uint8_t { VERSION, FULL };

	/* 초대가 안 된 이유 */
	enum class PARTY_RESULT : uint8_t
	{
		DECLINED,		/* 상대가 거절 */
		TIMEOUT,		/* 상대가 시간 안에 답하지 않음 */
		NOT_FOUND,		/* 상대가 없음 (나갔거나 잘못된 번호, 자기 자신) */
		IN_PARTY,		/* 상대가 이미 파티에 있음 */
		FULL,			/* 내 파티 인원이 가득 참 */
		NOT_LEADER,		/* 나는 파티원이라 초대할 수 없음 (파티장만) */
		BUSY,			/* 나 또는 상대가 이미 다른 초대를 기다리는 중 */
	};

	/* 인스턴스 번호 규칙 (같은 레벨이라도 번호가 다르면 서로 안 보이는 "다른 방")
	   - 엘븐가드(공용) = 0 → 모두 같은 방
	   - 세리아 방(개인) = 내 ID → 다른 사람과 절대 같지 않음 = 나만
	   - 던전(파티) = PARTY_INSTANCE_BASE + 파티 번호, 파티가 없으면 내 ID → 같은 파티만
	   세션 ID와 파티 번호가 겹치지 않게 파티 쪽은 0x8000부터 */
	constexpr uint16_t PARTY_INSTANCE_BASE = 0x8000;

#pragma pack(push, 1)
	/* 장소 = (레벨, 인스턴스, 방). 셋 다 같아야 같은 곳.
	   방 = 던전 안 방 번호 (방이 하나뿐인 레벨은 0). 방이 다르면 몬스터 번호가 같아도 다른 몬스터라 서로의 상태·HIT를 받지 않는다 */
	typedef struct tagNetPlace
	{
		uint8_t		iLevel = 0xFF;		/* LEVEL 값 (0xFF = 아직 모름) */
		uint16_t	iInstance = 0;
		uint8_t		iRoom = 0;

		bool Is_SameInstance(const tagNetPlace& Other) const { return iLevel == Other.iLevel && iInstance == Other.iInstance; }
		bool operator==(const tagNetPlace& Other) const { return Is_SameInstance(Other) && iRoom == Other.iRoom; }
		bool operator!=(const tagNetPlace& Other) const { return !(*this == Other); }
	} NET_PLACE;

	typedef struct tagPlayerInfo
	{
		uint16_t	iID = 0;
		char		szJob[JOB_NAME_LEN] = {};
		char		szName[PLAYER_NAME_LEN] = {};
	} PLAYER_INFO;

	typedef struct tagPktHello
	{
		PACKET_HEADER	Header;
		uint16_t		iVersion = PROTOCOL_VERSION;
		char			szJob[JOB_NAME_LEN] = {};
		char			szName[PLAYER_NAME_LEN] = {};
	} PKT_C_HELLO;

	typedef struct tagPktWelcome
	{
		PACKET_HEADER	Header;
		uint16_t		iMyID = 0;
		uint8_t			iNumOthers = 0;
		PLAYER_INFO		Others[MAX_PLAYERS] = {};		/* 앞에서 iNumOthers개만 유효. 고정 크기라 조립·검사가 단순 */
	} PKT_S_WELCOME;

	typedef struct tagPktReject
	{
		PACKET_HEADER	Header;
		REJECT_REASON	eReason = REJECT_REASON::VERSION;
	} PKT_S_REJECT;

	typedef struct tagPktJoin
	{
		PACKET_HEADER	Header;
		PLAYER_INFO	Member;
	} PKT_S_JOIN;

	typedef struct tagPktLeave
	{
		PACKET_HEADER	Header;
		uint16_t		iID = 0;
	} PKT_S_LEAVE;

	/* ---- 파티 ---- */
	typedef struct tagPktPartyInvite
	{
		PACKET_HEADER	Header;
		uint16_t		iTargetID = 0;
	} PKT_C_PARTY_INVITE;

	typedef struct tagPktPartyInvited
	{
		PACKET_HEADER	Header;
		uint16_t		iFromID = 0;
	} PKT_S_PARTY_INVITED;

	typedef struct tagPktPartyAnswer
	{
		PACKET_HEADER	Header;
		uint16_t		iFromID = 0;		/* 누구의 초대에 대한 답인가 */
		uint8_t			isAccept = 0;
	} PKT_C_PARTY_ANSWER;

	typedef struct tagPktPartyResult
	{
		PACKET_HEADER	Header;
		uint16_t		iTargetID = 0;		/* 초대했던 상대 */
		PARTY_RESULT	eResult = PARTY_RESULT::DECLINED;
	} PKT_S_PARTY_RESULT;

	typedef struct tagPktPartyUpdate
	{
		PACKET_HEADER	Header;
		uint16_t		iPartyID = 0;		/* 0 = 파티 없음 (탈퇴·해산) */
		uint16_t		iLeaderID = 0;
		uint8_t			iCount = 0;
		uint16_t		Members[MAX_PARTY] = {};	/* 들어온 순서. 앞에서 iCount개만 유효 */
	} PKT_S_PARTY_UPDATE;

	typedef struct tagPktPartyLeave
	{
		PACKET_HEADER	Header;
	} PKT_C_PARTY_LEAVE;

	typedef struct tagPktDungeonEnter
	{
		PACKET_HEADER	Header;
		char			szLevelFile[LEVEL_FILE_LEN] = {};	/* Data/levels/<파일>.json */
	} PKT_C_DUNGEON_ENTER;

	typedef struct tagPktDungeonEntered
	{
		PACKET_HEADER	Header;
		uint16_t		iPartyID = 0;		/* 서버가 아는 파티 번호 (0 = 혼자) */
		char			szLevelFile[LEVEL_FILE_LEN] = {};
	} PKT_S_DUNGEON_ENTER;

	/* 릴레이 패킷 공통 앞부분 */
	typedef struct tagRelayHeader
	{
		PACKET_HEADER	Header;
		uint16_t		iSenderID = 0;		/* 서버가 채움 */
	} RELAY_HEADER;

	/* 버프 하나의 상태 (STATE에 실림). 버프는 동작을 시작할 때(ACTION) 걸리지만, 상대가 내 화면에 나타나기 전에 건 버프
	   (다른 방·마을에서 걸고 들어옴, 방·레벨이 바뀌어 원격 캐릭터를 새로 만듦)는 ACTION을 못 받는다 → 상태로도 계속 보낸다 */
	constexpr uint32_t MAX_NET_BUFFS = 2;
	typedef struct tagNetBuff
	{
		char			szAction[CLIP_NAME_LEN] = {};	/* 버프를 건 동작 이름 → 받는 쪽이 동작 표에서 버프 데이터(문양·최대 개수)를 찾는다. 비면 빈 칸 */
		uint8_t			iStacks = 0;		/* 쌓인 개수 */
		uint8_t			iPad = 0;
		uint16_t		iTimeDs = 0;		/* 남은 시간 (0.1초 단위) */
	} NET_BUFF;

	/* 위치 상태 (120바이트 × 초당 20번 ≈ 2.4KB/초)
	   받는 쪽은 이 값들을 시각과 함께 쌓아 두고 0.1초 늦게, 두 값 사이를 채워(보간) 그린다 */
	typedef struct tagPktState
	{
		RELAY_HEADER	Relay;
		uint32_t		iTimeMs = 0;		/* 보낸 쪽 시계(ms). 받는 쪽이 스냅숏 사이 간격을 정확히 알기 위해 (받은 시각은 프레임 단위로 뭉쳐서 부정확) */
		NET_PLACE		Place;				/* 어느 장소에 있나. 다른 장소면 안 그린다 */
		int8_t			iDir = 1;			/* 1 오른쪽, -1 왼쪽 */
		uint8_t			iFlags = 0;			/* STATE_FLAG_* */
		float			fX = 0.f, fY = 0.f, fZ = 0.f;	/* x 좌우, y 깊이, z 높이 */
		float			fClipTime = 0.f;	/* 클립 시작부터 흐른 시간 → 받는 쪽이 같은 프레임으로 맞춤 */
		uint32_t		iLevelTimeMs = 0;	/* 이 레벨에 들어온 지 지난 시간(ms) → 가장 오래 있던 사람이 몬스터 방장 */
		uint16_t		iHP = 0, iMaxHP = 0;	/* 파티원 HUD (장소가 달라도 표시) */
		char			szClip[CLIP_NAME_LEN] = {};
		NET_BUFF		Buffs[MAX_NET_BUFFS] = {};
	} PKT_STATE;

	/* 동작 시작 이벤트 (39바이트, 동작을 시작할 때만)
	   받는 쪽은 위치와 같은 0.1초 지연 시점에 원격 캐릭터에 그 동작을 건다
	   → 동작 데이터의 이펙트·투사체·버프·슈퍼아머 외곽선이 그대로 나온다 (판정·데미지는 안 함) */
	typedef struct tagPktAction
	{
		RELAY_HEADER	Relay;
		uint32_t		iTimeMs = 0;		/* 보낸 쪽 시계(ms). STATE와 같은 시계 */
		NET_PLACE		Place;
		uint8_t			iFlags = 0;			/* ACTION_FLAG_* */
		char			szAction[CLIP_NAME_LEN] = {};	/* 동작 이름 (actions.json 키) */
	} PKT_ACTION;

	/* 몬스터 하나의 상태 (64바이트). 방장이 계산한 결과 그대로 */
	constexpr size_t MONSTER_CLIP_LEN = 16;
	/* 한 방 몬스터 수 상한: 방장이 방 전체를 패킷 하나로 보낸다 (12 + 48 × 64 = 3084바이트 ≤ MAX_PACKET_SIZE, 아래 static_assert).
	   넘으면 다른 사람 화면에서 넘친 몬스터가 "사라짐"으로 보이므로 레벨 데이터를 읽을 때 막는다 (Load_FieldData) */
	constexpr uint32_t MAX_NET_MONSTERS = 48;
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
		NET_PLACE		Place;
		uint8_t			iCount = 0;			/* 살아 있는(아직 안 사라진) 몬스터 수. 목록에 없는 번호 = 사라짐 */
	} PKT_MONSTER_STATE;

	/* 몬스터 때림 (39바이트). 판정은 때린 사람 화면 기준 → 방장은 위치를 다시 검사하지 않고 그대로 적용한다 */
	typedef struct tagPktHit
	{
		RELAY_HEADER	Relay;
		NET_PLACE		Place;
		uint8_t			iMonsterID = 0;
		uint8_t			iHit = 0;			/* 동작 안 hit 번호 */
		uint8_t			iFlags = 0;			/* HIT_FLAG_* */
		int8_t			iDir = 1;			/* 넉백 방향 */
		uint8_t			iPad = 0;
		char			szAction[CLIP_NAME_LEN] = {};	/* 동작 또는 투사체 이름 → 방장이 때린 사람의 동작 표에서 hit 데이터를 찾는다 */
	} PKT_HIT;

	/* 던전 결과 (24바이트, 클리어 순간 한 번). 각자 자기 기록만 보낸다 → 결과창은 받은 것을 모아 파티원 줄을 만든다 */
	typedef struct tagPktDungeonResult
	{
		RELAY_HEADER	Relay;
		NET_PLACE		Place;
		uint32_t		iTimeMs = 0;		/* 들어와서 클리어까지 */
		uint32_t		iDamage = 0;		/* 내가 몬스터에게 준 데미지 합 */
		uint16_t		iHits = 0;			/* 맞힌 횟수 */
		uint32_t		iTaken = 0;			/* 내가 받은 데미지 합 */
	} PKT_DUNGEON_RESULT;

	/* 다음 방으로 (11바이트). 지금 방(Place) 사람만 받아들인다 → 이미 옮겼거나 다른 던전이면 무시 */
	typedef struct tagPktRoomMove
	{
		RELAY_HEADER	Relay;
		NET_PLACE		Place;				/* 보낸 사람이 있던 방 */
		uint8_t			iNextRoom = 0;
	} PKT_ROOM_MOVE;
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
	static_assert(sizeof(NET_PLACE) == 4, "place size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(NET_BUFF) == 28, "buff entry size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_STATE) == 120, "state packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_ACTION) == 39, "action packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(NET_MONSTER) == 64, "monster entry size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_MONSTER_STATE) == 15, "monster state header size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_HIT) == 39, "hit packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_DUNGEON_RESULT) == 24, "dungeon result packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_ROOM_MOVE) == 11, "room move packet size changed: check PROTOCOL_VERSION");
	static_assert(sizeof(PKT_MONSTER_STATE) + MAX_NET_MONSTERS * sizeof(NET_MONSTER) <= Engine::MAX_PACKET_SIZE, "monster state packet too big");
}
