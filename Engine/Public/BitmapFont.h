#pragma once

#include "Component.h"

NS_BEGIN(Engine)

class CSpriteSheet;

/* 비트맵 글꼴: 글자마다 미리 구운 그림(아틀라스 한 장)을 이어 붙여 문장을 그린다 (tools/make_font.py가 만든 파일)

   왜 비트맵 글꼴인가
   - DirectX 11에는 글자를 그리는 기능이 없다. DirectWrite를 섞으면 D2D 장치·렌더 타깃 공유가 필요하고 배치 렌더링과 따로 논다.
   - 글자도 스프라이트 한 장씩이면 기존 SpriteBatch로 같이 그려지고(텍스처가 같으면 한 번에), 깊이 정렬·카메라도 그대로 쓴다.
   - 대가: 구운 글자만 나온다 → ASCII + 완성형 한글 2350자를 통째로 구워 둔다 (없는 글자는 '?')

   글자 하나 그리기: 펜 위치(줄 왼쪽 위) + 그 글자 그림의 (ox, oy) 자리에 그리고, 펜을 advance만큼 오른쪽으로.
   글자는 흰색 + 검은 테두리로 구워져 있어서 색을 곱하면 글자만 그 색이 되고 테두리는 검정으로 남는다 */
class ENGINE_DLL CBitmapFont final : public CComponent
{
public:
	enum class ALIGN { LEFT, CENTER, RIGHT };

	typedef struct tagTextDesc
	{
		float2_t	vPos = {};					/* 줄 위쪽 기준점: LEFT = 왼쪽 위, CENTER = 가운데 위, RIGHT = 오른쪽 위 */
		float4_t	vColor = { 1.f, 1.f, 1.f, 1.f };
		RENDERGROUP	eGroup = { RENDERGROUP::UI };
		f32_t		fSortY = {};
		ALIGN		eAlign = { ALIGN::LEFT };
	} TEXT_DESC;

private:
	/* 글자 표: 프로토타입과 복제본이 같이 쓴다 (2500자 표를 복제할 때마다 복사하지 않게) */
	typedef struct tagFontData
	{
		unordered_map<char32_t, uint32_t>	Glyphs;			/* 유니코드 → 프레임 번호 */
		vector<f32_t>						Advances;		/* 프레임 번호 → 다음 글자까지 거리 */
		f32_t								fLineHeight = {};
		uint32_t							iFallback = {};	/* 없는 글자 대신 ('?') */
	} FONT_DATA;

private:
	CBitmapFont(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CBitmapFont(const CBitmapFont& Prototype) = default;

public:
	virtual ~CBitmapFont() = default;

public:
	virtual HRESULT Initialize_Prototype(const tchar_t* pAtlasFilePath, const tchar_t* pFontFilePath);
	virtual HRESULT Initialize(void* pArg) override;

public:
	/* strText = UTF-8 (게임 데이터·네트워크 이름이 모두 UTF-8) */
	void Draw(const string& strText, const TEXT_DESC& Desc) const;
	f32_t Measure(const string& strText) const;			/* 문장 폭(px) */
	f32_t Get_LineHeight() const { return m_pData->fLineHeight; }

	/* UTF-8 → 유니코드 글자들. 잘못된 바이트는 건너뛴다 */
	static void Decode_UTF8(const string& strText, vector<char32_t>& Out);

private:
	uint32_t Find_Glyph(char32_t Code) const;

private:
	shared_ptr<CSpriteSheet>		m_pSheet = { nullptr };
	shared_ptr<const FONT_DATA>		m_pData = { nullptr };

public:
	static unique_ptr<CBitmapFont> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAtlasFilePath, const tchar_t* pFontFilePath);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
