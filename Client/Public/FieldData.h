#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Client)

/* 필드 레벨(세리아 방·엘븐가드·던전) 하나의 데이터: Resources/Data/levels/<이름>.json
   레벨마다 다른 것은 코드가 아니라 이 파일이 정한다 (로더는 무엇을 읽을지, 레벨은 어떻게 배치할지 여기서 본다) */
typedef struct tagPortalDesc
{
	f32_t fBox[4] = {};				/* 바닥 영역 [왼쪽, 위(y), 오른쪽, 아래(y)]. 로컬 플레이어 발이 들어오면 이동 */
	LEVEL eTo = { LEVEL::END };
	string strUI;					/* 비어 있지 않으면 바로 이동하지 않고 이 창을 연다 ("dungeon_select") */
} PORTAL_DESC;

/* 배경 레이어 하나: 시트 한 장을 (x, y)부터 가로로 반복해서 그린다. 목록 순서 = 그리는 순서 (뒤 → 앞) */
typedef struct tagMapLayer
{
	string strSheet;					/* Resources/Sprites/maps/<시트>.png/.json (예: "elvengard/back_far") */
	f32_t fX = {}, fY = {};				/* 첫 장의 왼쪽 위 (프레임 오프셋은 시트가 더한다) */
	f32_t fStep = {};					/* 반복 간격 (0 = 한 장만) */
	uint32_t iCount = {};				/* 반복 횟수 (0 = 맵 폭을 채울 때까지) */
	vector<uint32_t> Frames = { 0 };	/* 반복할 때마다 차례로 쓰는 프레임 */
	f32_t fParallax = { 1.f };			/* 카메라를 따라 움직이는 비율 (1 = 바닥과 같이, 0.5 = 절반 속도로 = 멀리 있음) */
	bool_t isAdditive = { false };		/* 빛 연출용 가산 블렌드 */
} MAP_LAYER;

/* 맵 오브젝트 하나 (건물·나무·표지판·돌길 등): 시트의 캔버스 왼쪽 위를 (x, y)에 놓는다.
   기본 프레임 위에 애니메이션 구간을 겹쳐 그릴 수 있다 (대장간 = 바탕 0 + 불 1~8) */
typedef struct tagMapObject
{
	enum class LAYER { BACK, SORT, FRONT, END };	/* BACK: 캐릭터 뒤 (배경 다음) / SORT: 캐릭터와 깊이 정렬 / FRONT: 항상 캐릭터 앞 */

	string strSheet;
	f32_t fX = {}, fY = {};
	int32_t iFrame = { 0 };				/* 기본 프레임 (-1 = 없음) */
	int32_t iAnimStart = { -1 };		/* 애니메이션 구간 (-1 = 없음) */
	int32_t iAnimEnd = { -1 };
	f32_t fFps = { 10.f };
	bool_t isAdditive = { false };
	LAYER eLayer = { LAYER::BACK };
	f32_t fSortY = { -1.f };			/* SORT일 때 정렬 기준 y (-1 = 기본 프레임 아래쪽) */
} MAP_OBJECT;

typedef struct tagMonsterSpawn
{
	string strName;
	float3_t vPosition = {};
} MONSTER_SPAWN;

/* 네트워크에서 이 레벨을 누구와 같이 쓰나 (인스턴스 번호 규칙은 Packet.h PARTY_INSTANCE_BASE 위 설명) */
enum class NET_INSTANCE { SHARED, PRIVATE, PARTY };

typedef struct tagFieldData
{
	f32_t fWidth = { 1280.f };			/* 맵 폭 (카메라가 맵 밖을 보지 않게 막는다. 화면보다 좁으면 가운데) */
	vector<MAP_LAYER> Layers;
	vector<MAP_OBJECT> Objects;
	vector<string> Palette;				/* "palette" 폴더(Resources/Sprites/maps/<폴더>)의 모든 시트: 맵 편집 창에서 오브젝트로 추가할 수 있는 것 */
	f32_t fFloor[4] = { 30.f, 420.f, 1250.f, 590.f };	/* 왼쪽, 위, 오른쪽, 아래 */
	bool_t isSkillEnabled = { false };	/* 마을 false, 던전 true */
	NET_INSTANCE eInstance = { NET_INSTANCE::SHARED };	/* "instance": "shared"(엘븐가드, 모두) / "private"(세리아 방, 나만) / "party"(던전, 같은 파티만) */
	map<string, float3_t> Spawns;		/* 이전 레벨 이름 → 시작 위치 ("default" = 그 밖) */
	vector<PORTAL_DESC> Portals;
	vector<MONSTER_SPAWN> Monsters;
	LEVEL eClearTo = { LEVEL::END };	/* 몬스터를 다 잡으면 돌아갈 레벨 (END = 클리어 없음) */

	/* 이전 레벨에 맞는 시작 위치 */
	float3_t Get_Spawn(LEVEL ePrevLevel) const;
	/* 배경·오브젝트·팔레트 시트 이름 (중복 제거, 로더용) */
	vector<string> Get_SheetNames() const;
	/* 몬스터 종류 이름 (중복 제거, 로더용) */
	vector<string> Get_MonsterNames() const;
} FIELD_DATA;

/* 던전 목록: Resources/Data/dungeons.json (던전 선택 창이 보여 주는 것) */
typedef struct tagDungeonEntry
{
	string strName;
	string strLevelFile;				/* Resources/Data/levels/<파일>.json (비어 있으면 아직 못 들어감) */
	string strIcon;						/* 지도 아이콘 시트 ui/<이름> (원작 sprite_worldmap_act1, 프레임 오프셋 = 지도 위 위치) */
} DUNGEON_ENTRY;

typedef struct tagDungeonList
{
	string strMap;						/* 지도 시트 ui/<이름> (800x600) */
	vector<DUNGEON_ENTRY> Dungeons;
} DUNGEON_LIST;

HRESULT Load_DungeonList(DUNGEON_LIST& Out);

/* 던전 선택 창 → 던전 레벨로 넘기는 값. 메인 스레드가 레벨을 바꾸기 전에 쓰고,
   로더 스레드는 그 뒤에 만들어지므로(스레드 생성이 순서를 보장) 잠금 없이 읽는다 */
typedef struct tagDungeonRequest
{
	string strLevelFile = { "dungeon" };
} DUNGEON_REQUEST;

inline DUNGEON_REQUEST g_tDungeonRequest;

/* 레벨 ↔ 이름 (데이터 파일 이름, JSON의 "to"·"spawns" 키) */
const char* Get_LevelName(LEVEL eLevel);
LEVEL Find_Level(const string& strName);
bool_t Is_FieldLevel(LEVEL eLevel);

HRESULT Load_FieldData(LEVEL eLevel, FIELD_DATA& Out);
/* 맵 편집 결과 저장: 파일의 "width"·"layers"·"objects"만 바꾸고 나머지 키는 그대로 둔다 */
HRESULT Save_FieldMap(LEVEL eLevel, const FIELD_DATA& Data);

NS_END
