#include "BitmapFont.h"

#include "SpriteSheet.h"

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

CBitmapFont::CBitmapFont(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext)
	: CComponent { pDevice, pContext }
{
}

HRESULT CBitmapFont::Initialize_Prototype(const tchar_t* pAtlasFilePath, const tchar_t* pFontFilePath)
{
	/* 그림은 기존 스프라이트 시트가 읽는다 (JSON의 frames 형식이 같음) */
	m_pSheet = CSpriteSheet::Create(m_pDevice, m_pContext, pAtlasFilePath, pFontFilePath);
	if (!m_pSheet)
		return E_FAIL;

	ifstream File(pFontFilePath);
	if (!File.is_open())
		return E_FAIL;
	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded() || !Json.contains("chars") || !Json.contains("advance"))
		return E_FAIL;

	auto pData = make_shared<FONT_DATA>();
	const auto& Chars = Json["chars"];
	const auto& Advances = Json["advance"];
	if (Chars.size() != Advances.size() || Chars.size() != m_pSheet->Get_NumFrames())
		return E_FAIL;

	pData->Advances.reserve(Advances.size());
	for (uint32_t i = 0; i < Chars.size(); ++i)
	{
		pData->Glyphs[static_cast<char32_t>(Chars[i].get<uint32_t>())] = i;
		pData->Advances.push_back(Advances[i].get<f32_t>());
	}
	pData->fLineHeight = Json.value("line_height", 12.f);

	auto iter = pData->Glyphs.find(U'?');
	pData->iFallback = (iter != pData->Glyphs.end()) ? iter->second : 0;

	m_pData = pData;
	return S_OK;
}

HRESULT CBitmapFont::Initialize(void* pArg)
{
	return S_OK;
}

void CBitmapFont::Decode_UTF8(const string& strText, vector<char32_t>& Out)
{
	/* UTF-8: 첫 바이트의 앞쪽 비트가 몇 바이트짜리 글자인지 알려 준다
	   0xxxxxxx = 1바이트(ASCII) / 110xxxxx = 2 / 1110xxxx = 3 (한글) / 11110xxx = 4. 뒤따르는 바이트는 10xxxxxx */
	Out.clear();
	const size_t iSize = strText.size();
	for (size_t i = 0; i < iSize;)
	{
		const uint8_t c = static_cast<uint8_t>(strText[i]);
		uint32_t iLen = 0;
		char32_t Code = 0;
		if (c < 0x80)					{ iLen = 1; Code = c; }
		else if ((c & 0xE0) == 0xC0)	{ iLen = 2; Code = c & 0x1F; }
		else if ((c & 0xF0) == 0xE0)	{ iLen = 3; Code = c & 0x0F; }
		else if ((c & 0xF8) == 0xF0)	{ iLen = 4; Code = c & 0x07; }
		else { ++i; continue; }			/* 중간 바이트로 시작 = 깨진 글자 → 건너뜀 */

		if (i + iLen > iSize)
			break;
		bool_t isValid = true;
		for (uint32_t k = 1; k < iLen; ++k)
		{
			const uint8_t cc = static_cast<uint8_t>(strText[i + k]);
			if ((cc & 0xC0) != 0x80)
			{
				isValid = false;
				break;
			}
			Code = (Code << 6) | (cc & 0x3F);
		}
		if (isValid)
			Out.push_back(Code);
		i += isValid ? iLen : 1;
	}
}

uint32_t CBitmapFont::Find_Glyph(char32_t Code) const
{
	auto iter = m_pData->Glyphs.find(Code);
	return iter != m_pData->Glyphs.end() ? iter->second : m_pData->iFallback;
}

f32_t CBitmapFont::Measure(const string& strText) const
{
	vector<char32_t> Codes;
	Decode_UTF8(strText, Codes);
	f32_t fWidth = 0.f;
	for (char32_t Code : Codes)
		fWidth += m_pData->Advances[Find_Glyph(Code)];
	return fWidth;
}

void CBitmapFont::Draw(const string& strText, const TEXT_DESC& Desc) const
{
	vector<char32_t> Codes;
	Decode_UTF8(strText, Codes);

	f32_t fWidth = 0.f;
	for (char32_t Code : Codes)
		fWidth += m_pData->Advances[Find_Glyph(Code)];

	f32_t fPenX = Desc.vPos.x;
	if (ALIGN::CENTER == Desc.eAlign)
		fPenX -= fWidth * 0.5f;
	else if (ALIGN::RIGHT == Desc.eAlign)
		fPenX -= fWidth;

	/* 정수 픽셀에 맞춘다 (도트 글자가 반 픽셀에 걸리면 번져 보임) */
	fPenX = roundf(fPenX);
	const f32_t fPenY = roundf(Desc.vPos.y);

	CSpriteSheet::DRAW_DESC DrawDesc{};
	DrawDesc.vColor = Desc.vColor;
	DrawDesc.eGroup = Desc.eGroup;
	DrawDesc.fSortY = Desc.fSortY;
	for (char32_t Code : Codes)
	{
		const uint32_t iGlyph = Find_Glyph(Code);
		DrawDesc.iFrame = iGlyph;
		DrawDesc.vFootPos = float2_t(fPenX, fPenY);		/* 기준점 (0, 0) → 그림 왼쪽 위 = 펜 + (ox, oy) */
		m_pSheet->Draw(DrawDesc);
		fPenX += m_pData->Advances[iGlyph];
	}
}

unique_ptr<CBitmapFont> CBitmapFont::Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pAtlasFilePath, const tchar_t* pFontFilePath)
{
	auto pInstance = unique_ptr<CBitmapFont>(new CBitmapFont(pDevice, pContext));

	if (FAILED(pInstance->Initialize_Prototype(pAtlasFilePath, pFontFilePath)))
	{
		MSG_BOX("Failed to Created: CBitmapFont");
		return nullptr;
	}

	return pInstance;
}

shared_ptr<CPrototype> CBitmapFont::Clone(void* pArg)
{
	auto pInstance = shared_ptr<CBitmapFont>(new CBitmapFont(*this));

	if (FAILED(pInstance->Initialize(pArg)))
	{
		MSG_BOX("Failed to Cloned: CBitmapFont");
		return nullptr;
	}

	return pInstance;
}
