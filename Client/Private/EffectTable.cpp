#include "EffectTable.h"

#include "GameInstance.h"

#include <fstream>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

static const char* const PASS_NAMES[ETOUI(SPRITE_PASS::END)] = { "alpha", "add", "outline", "silhouette" };

f32_t tagEffectDesc::Get_Duration() const
{
	uint32_t iMaxFrames = {};
	for (auto& Layer : Layers)
		iMaxFrames = max(iMaxFrames, Layer.iFrameTo - Layer.iFrameFrom + 1);

	f32_t fDuration = fFps > 0.f ? iMaxFrames / fFps : 0.f;
	for (auto& Part : Parts)
	{
		if (Part.pDesc && Part.pDesc != this)
			fDuration = max(fDuration, Part.fDelay + (Part.fLife > 0.f ? Part.fLife : Part.pDesc->Get_Duration()));
	}
	return fDuration;
}

HRESULT CEffectTable::Load(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, const tchar_t* pFilePath, const wstring_t& strSpriteDir)
{
	ifstream File(pFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded() || !Json.is_object())
		return E_FAIL;

	m_strFilePath = pFilePath;
	m_Effects.clear();

	for (auto& [strName, Item] : Json.items())
	{
		EFFECT_DESC Desc{};
		Desc.strName = strName;
		Desc.strSheet = Item.value("sheet", strName);
		Desc.fFps = Item.value("fps", Desc.fFps);
		if (Item.contains("scale"))
		{
			if (Item["scale"].is_array() && 2 == Item["scale"].size())
				Desc.vScale = float2_t(Item["scale"][0], Item["scale"][1]);
			else if (Item["scale"].is_number())
				Desc.vScale = float2_t(Item["scale"].get<f32_t>(), Item["scale"].get<f32_t>());
		}

		if (Item.contains("parts") && Item["parts"].is_array())
		{
			for (auto& PartItem : Item["parts"])
			{
				EFFECT_PART Part{};
				Part.strName = PartItem.value("name", string());
				Part.fDelay = PartItem.value("delay", 0.f);
				if (PartItem.contains("offset") && 3 == PartItem["offset"].size())
					Part.vOffset = float3_t(PartItem["offset"][0], PartItem["offset"][1], PartItem["offset"][2]);
				Part.fLife = PartItem.value("life", 0.f);
				Part.isLoop = PartItem.value("loop", false);
				if (PartItem.contains("fade") && 2 == PartItem["fade"].size())
				{
					Part.fFadeIn = PartItem["fade"][0];
					Part.fFadeOut = PartItem["fade"][1];
				}
				if (PartItem.contains("orbit") && 4 == PartItem["orbit"].size())
					Part.vOrbit = float4_t(PartItem["orbit"][0], PartItem["orbit"][1], PartItem["orbit"][2], PartItem["orbit"][3]);
				Part.fOrbitEnd = PartItem.value("orbit_end", -1.f);
				Part.isFlip = PartItem.value("flip", false);
				Part.fSortOffset = PartItem.value("sort", 0.f);
				Part.fScale = PartItem.value("scale", 1.f);
				Desc.Parts.push_back(Part);
			}
		}
		Desc.isGround = Item.value("ground", false);
		if (Item.contains("shake") && 2 == Item["shake"].size())
		{
			Desc.fShakeStrength = Item["shake"][0];
			Desc.fShakeTime = Item["shake"][1];
		}
		if (Item.contains("pivot"))
			Desc.vPivot = float2_t(Item["pivot"][0], Item["pivot"][1]);

		if (Item.contains("layers") && Item["layers"].is_array())
		{
			for (auto& LayerItem : Item["layers"])
			{
				EFFECT_LAYER Layer{};
				Layer.iFrameFrom = LayerItem["frames"][0];
				Layer.iFrameTo = LayerItem["frames"][1];
				Layer.ePass = (LayerItem.value("blend", string("alpha")) == PASS_NAMES[ETOUI(SPRITE_PASS::ADDITIVE)]) ? SPRITE_PASS::ADDITIVE : SPRITE_PASS::NORMAL;
				Desc.Layers.push_back(Layer);
			}
		}

		/* 그림 없이 하위 이펙트만 있는 이펙트 (조합용) */
		if (Desc.Layers.empty())
		{
			m_Effects.emplace(strName, Desc);
			continue;
		}

		/* 같은 시트는 한 번만 만든다 */
		for (auto& [strOther, Other] : m_Effects)
		{
			if (Other.strSheet == Desc.strSheet)
			{
				Desc.pSheet = Other.pSheet;
				break;
			}
		}

		if (!Desc.pSheet)
		{
			const wstring_t strBase = strSpriteDir + wstring_t(Desc.strSheet.begin(), Desc.strSheet.end());
			Desc.pSheet = CSpriteSheet::Create(pDevice, pContext, (strBase + TEXT(".png")).c_str(), (strBase + TEXT(".json")).c_str());
			if (!Desc.pSheet)
				return E_FAIL;
		}

		m_Effects.emplace(strName, Desc);
	}

	/* 하위 이펙트는 이름으로 찾아 둔다 (map이라 주소가 바뀌지 않는다) */
	for (auto& [strName, Desc] : m_Effects)
	{
		for (auto& Part : Desc.Parts)
			Part.pDesc = Find(Part.strName);
	}

	return S_OK;
}

HRESULT CEffectTable::Save() const
{
	nlohmann::ordered_json Json = nlohmann::ordered_json::object();

	for (auto& [strName, Desc] : m_Effects)
	{
		nlohmann::ordered_json Item = nlohmann::ordered_json::object();
		if (!Desc.Layers.empty())
		{
			Item["sheet"] = Desc.strSheet;
			Item["pivot"] = { Desc.vPivot.x, Desc.vPivot.y };
			Item["fps"] = Desc.fFps;
		}
		if (Desc.vScale.x != Desc.vScale.y)
			Item["scale"] = { Desc.vScale.x, Desc.vScale.y };
		else if (1.f != Desc.vScale.x)
			Item["scale"] = Desc.vScale.x;
		if (Desc.isGround)
			Item["ground"] = true;
		if (Desc.fShakeStrength > 0.f)
			Item["shake"] = { Desc.fShakeStrength, Desc.fShakeTime };

		nlohmann::ordered_json Layers = nlohmann::ordered_json::array();
		for (auto& Layer : Desc.Layers)
			Layers.push_back({ { "frames", { Layer.iFrameFrom, Layer.iFrameTo } }, { "blend", PASS_NAMES[ETOUI(Layer.ePass)] } });
		if (!Layers.empty())
			Item["layers"] = Layers;

		if (!Desc.Parts.empty())
		{
			nlohmann::ordered_json Parts = nlohmann::ordered_json::array();
			for (auto& Part : Desc.Parts)
			{
				nlohmann::ordered_json PartItem = { { "name", Part.strName } };
				if (0.f != Part.fDelay)		PartItem["delay"] = Part.fDelay;
				if (0.f != Part.vOffset.x || 0.f != Part.vOffset.y || 0.f != Part.vOffset.z)
					PartItem["offset"] = { Part.vOffset.x, Part.vOffset.y, Part.vOffset.z };
				if (0.f != Part.fLife)		PartItem["life"] = Part.fLife;
				if (Part.isLoop)			PartItem["loop"] = true;
				if (0.f != Part.fFadeIn || 0.f != Part.fFadeOut)
					PartItem["fade"] = { Part.fFadeIn, Part.fFadeOut };
				if (0.f != Part.vOrbit.x || 0.f != Part.vOrbit.y)
					PartItem["orbit"] = { Part.vOrbit.x, Part.vOrbit.y, Part.vOrbit.z, Part.vOrbit.w };
				if (Part.fOrbitEnd >= 0.f)	PartItem["orbit_end"] = Part.fOrbitEnd;
				if (Part.isFlip)			PartItem["flip"] = true;
				if (0.f != Part.fSortOffset)	PartItem["sort"] = Part.fSortOffset;
				if (1.f != Part.fScale)		PartItem["scale"] = Part.fScale;
				Parts.push_back(PartItem);
			}
			Item["parts"] = Parts;
		}

		Json[strName] = Item;
	}

	ofstream File(m_strFilePath);
	if (!File.is_open())
		return E_FAIL;

	File << Json.dump(2);

	return S_OK;
}

const EFFECT_DESC* CEffectTable::Find(const string& strName) const
{
	auto iter = m_Effects.find(strName);

	return m_Effects.end() == iter ? nullptr : &iter->second;
}
