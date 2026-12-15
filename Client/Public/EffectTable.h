#pragma once

#include "Client_Defines.h"
#include "Engine_Defines.h"

NS_BEGIN(Engine)
class CSpriteSheet;
NS_END

NS_BEGIN(Client)

/* 이펙트 레이어 하나: 시트의 프레임 구간을 어떤 블렌드로 재생할지.
   원작 이펙트 IMG는 밝은 빛(가산) 프레임과 어두운 그림자(일반 알파) 프레임이 한 파일에 같이 있고, 둘을 동시에 재생한다 */
typedef struct tagEffectLayer
{
	uint32_t iFrameFrom = {};
	uint32_t iFrameTo = {};
	SPRITE_PASS ePass = { SPRITE_PASS::NORMAL };
} EFFECT_LAYER;

/* 이펙트 조합의 하위 이펙트 하나: 부모가 생긴 뒤 fDelay초에 부모 위치 + vOffset(바라보는 방향 기준 x)에 생긴다.
   여러 이펙트가 시간차로 나오는 스킬(마법진 → 구슬 → 폭발)을 코드 없이 데이터로 짠다 */
typedef struct tagEffectPart
{
	string strName;							/* 같은 표의 이펙트 이름 */
	const struct tagEffectDesc* pDesc = { nullptr };	/* 읽은 뒤 이름으로 찾아 둔다 */
	f32_t fDelay = {};
	float3_t vOffset = {};					/* x 앞쪽, y 깊이, z 높이 */
	f32_t fLife = {};						/* 0 = 이펙트 길이만큼. 더 길면 isLoop에 따라 반복 또는 마지막 프레임 유지 */
	bool_t isLoop = { false };
	f32_t fFadeIn = {}, fFadeOut = {};		/* 처음·마지막 이만큼 동안 투명 → 불투명 → 투명 */
	float4_t vOrbit = {};					/* 공전: x 반지름, y(깊이) 반지름, 도/초, 시작 각도(도). 반지름 0이면 공전 없음 */
	f32_t fOrbitEnd = { -1.f };				/* 부모가 생기고 이 시각 이후로는 각도를 멈춘다 (-1 = 계속). 같은 공전 값의 폭발을 구슬이 있던 자리에 */
	bool_t isFlip = { false };				/* 좌우 반전 (반쪽 그림 두 장으로 원 만들기) */
	f32_t fSortOffset = {};					/* 깊이 정렬 y만 옮긴다 (마법진 뒤쪽 반은 캐릭터 뒤, 앞쪽 반은 앞) */
	f32_t fScale = { 1.f };					/* 이 하위 이펙트만 크기 배율 (빙인 가시가 점점 커짐) */
} EFFECT_PART;

/* 이펙트 하나 (<직업>_effects.json 한 항목) */
typedef struct tagEffectDesc
{
	string strName;
	string strSheet;						/* Resources/Sprites/<직업>/ 아래 아틀라스 이름 (확장자 없이) */
	shared_ptr<CSpriteSheet> pSheet;
	float2_t vPivot = {};					/* 원본 캔버스에서 캐릭터 발밑이 오는 점 */
	f32_t fFps = { 25.f };
	float2_t vScale = { 1.f, 1.f };			/* 발밑(기준점) 기준 크기 배율. 바닥 문양은 세로를 눌러 비스듬히 본 원으로 */
	vector<EFFECT_LAYER> Layers;			/* 그리는 순서 = 뒤에서 앞으로 */
	bool_t isGround = { false };			/* 바닥에 깔린다 (균열·충격 고리): 그림자 그룹 = 모든 캐릭터 뒤 */
	f32_t fShakeStrength = {};				/* 생길 때 카메라 흔들림 세기(px)·시간(초). 0이면 없음 */
	f32_t fShakeTime = {};
	vector<EFFECT_PART> Parts;				/* 같이 생기는 하위 이펙트들 (그림 없이 parts만 있는 이펙트도 된다) */
	string strSound;						/* 보이기 시작할 때 나는 소리 (sounds.json 태그). 하위 이펙트면 delay가 지나 보이는 순간 */

	f32_t Get_Duration() const;				/* 가장 긴 레이어 길이 (초) */
} EFFECT_DESC;

/* 이펙트 표 하나 (직업·몬스터 종류·공용 피격 이펙트): 데이터 파일 + 시트 묶음 이름(owner).
   시트(텍스처)는 프레임워크 방식 그대로 로더 스레드가 프로토타입으로 한 번 등록하고(Ready_SheetPrototypes),
   표를 읽을 때(Load)는 프로토타입을 복제해 쓴다 → 텍스처는 공유, 같은 캐릭터가 여러 명이어도 한 번만 읽는다.
   게임 도중 객체가 생겨도(원격 플레이어 합류) 디스크를 읽지 않는다 */
class CEffectTable final
{
public:
	/* 로더 스레드: 데이터 파일에 나온 시트를 iLevel 프로토타입으로 등록 (이미 있으면 건너뜀).
	   strSpriteDir = 시트 폴더 (예: ../Resources/Sprites/asura/) */
	static HRESULT Ready_SheetPrototypes(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext,
		uint32_t iLevel, const string& strOwner, const wstring_t& strDataPath, const wstring_t& strSpriteDir);
	/* 시트 프로토타입 이름: Prototype_Component_SpriteSheet_Effect_<owner>_<시트> */
	static wstring_t Make_SheetTag(const string& strOwner, const string& strSheet);

	/* 데이터를 읽고 시트는 iSheetLevel 프로토타입에서 복제한다 (Ready_SheetPrototypes를 먼저) */
	HRESULT Load(const wstring_t& strDataPath, uint32_t iSheetLevel, const string& strOwner);
	HRESULT Save() const;

	const EFFECT_DESC* Find(const string& strName) const;
	map<string, EFFECT_DESC>& Get_Effects() { return m_Effects; }		/* 에디터용 */

private:
	wstring_t m_strFilePath;
	map<string, EFFECT_DESC> m_Effects;
};

NS_END
