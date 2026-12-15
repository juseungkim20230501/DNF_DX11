#ifndef Engine_Enum_h__
#define Engine_Enum_h__

namespace Engine
{
	enum class WINMODE { FULL, WIN, END };

	/* 이 순서대로 그린다. ACTOR만 깊이(y) 순으로 정렬하고 나머지는 넣은 순서 그대로 */
	enum class RENDERGROUP { BACKGROUND, SHADOW, ACTOR, EFFECT, UI, END };

	/* 스프라이트를 그리는 셰이더 pass (Shader_Sprite.hlsl pass 순서와 같다).
	   NORMAL: 알파 블렌드 / ADDITIVE: 밝기를 더함 (검은 배경 빛 이펙트)
	   OUTLINE: 실루엣 바깥 테두리만 정점 색으로 칠한다 (넓혀 그린 사각형에서 주변에 불투명 픽셀이 있는 투명 픽셀) */
	/* 셰이더 pass 번호와 같은 순서. SILHOUETTE: 그림 모양대로 정점 색 한 가지로 칠한다 (슈퍼아머가 생길 때 크게 그린 실루엣) */
	enum class SPRITE_PASS { NORMAL, ADDITIVE, OUTLINE, SILHOUETTE, END };

	enum class STATE { RIGHT, UP, LOOK, POSITION, END };

	/* 서버 연결 상태 (CNetClient). GameInstance가 돌려주므로 클래스 밖에 둔다 (GameInstance.h가 NetClient.h를 포함하지 않게) */
	enum class NET_STATE : uint8_t
	{
		IDLE,				/* 연결 안 함 */
		CONNECTING,			/* 수신 스레드가 접속 시도 중 */
		CONNECTED,
		CONNECT_FAILED,		/* 서버 없음·시간 초과 → 오프라인으로 계속 */
		DISCONNECTED,		/* 연결됐다가 끊김(서버 종료 등) */
	};

	/* 소리 볼륨 그룹 (CSound_Manager): 전체 / 배경음 / 효과음 */
	enum class SOUND_GROUP { MASTER, BGM, SFX, END };

	enum class D3DTS { VIEW, PROJ, END };

	enum class DIM { LB, RB, WHEEL, END };

	enum class DIMM { X, Y, WHEEL, END };
}
#endif // Engine_Enum_h__
