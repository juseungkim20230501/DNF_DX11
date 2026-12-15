#include "EffectTable.h"

#include "GameInstance.h"


#include "JsonUtil.h"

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

/* 그림이 있는 이펙트(layers가 비어 있지 않음)의 시트 이름. 없으면 빈 문자열 (조합 전용) */
static string Get_SheetName(const string& strName, const json_t& Item)
{
	auto iter = Item.find("layers");
	if (iter == Item.end() || !iter->is_array() || iter->empty())
		return string();

	return Item.value("sheet", strName);
}

wstring_t CEffectTable::Make_SheetTag(const string& strOwner, const string& strSheet)
{
	return TEXT("Prototype_Component_SpriteSheet_Effect_") + To_Wide(strOwner) + TEXT("_") + To_Wide(strSheet);
}

HRESULT CEffectTable::Ready_SheetPrototypes(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext,
	uint32_t iLevel, const string& strOwner, const wstring_t& strDataPath, const wstring_t& strSpriteDir)
{
	json_t Json;
	if (!Json_Load(strDataPath, Json))
		return S_OK;		/* 이펙트 표가 없는 캐릭터 (고블린 등) */

	CGameInstance& GameInstance = CGameInstance::Get();
	for (auto& [strName, Item] : Json.items())
	{
		const string strSheet = Get_SheetName(strName, Item);
		if (strSheet.empty())
			continue;

		const wstring_t strTag = Make_SheetTag(strOwner, strSheet);
		if (GameInstance.Has_Prototype(iLevel, strTag))
			continue;		/* 여러 이펙트가 같은 시트를 쓴다 */

		const wstring_t strBase = strSpriteDir + To_Wide(strSheet);
		if (FAILED(GameInstance.Add_Prototype(iLevel, strTag,
			CSpriteSheet::Create(pDevice, pContext, (strBase + TEXT(".png")).c_str(), (strBase + TEXT(".json")).c_str()))))
			return E_FAIL;
	}

	return S_OK;
}

HRESULT CEffectTable::Load(const wstring_t& strDataPath, uint32_t iSheetLevel, const string& strOwner)
{
	json_t Json;
	if (!Json_Load(strDataPath, Json, true))
		return E_FAIL;

	m_strFilePath = strDataPath;
	m_Effects.clear();

	for (auto& [strName, Item] : Json.items())
	{
		EFFECT_DESC Desc{};
		Desc.strName = strName;
		Desc.strSheet = Item.value("sheet", strName);
		Desc.fFps = Item.value("fps", Desc.fFps);
		if (Item.contains("scale"))
		{
			if (Item["scale"].is_array())
				Json_ReadFloat2(Item, "scale", Desc.vScale);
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
				Json_ReadFloat3(PartItem, "offset", Part.vOffset);
				Part.fLife = PartItem.value("life", 0.f);
				Part.isLoop = PartItem.value("loop", false);
				f32_t fFade[2] = { Part.fFadeIn, Part.fFadeOut };
				if (Json_ReadRange(PartItem, "fade", fFade))
				{
					Part.fFadeIn = fFade[0];
					Part.fFadeOut = fFade[1];
				}
				Json_ReadFloat4(PartItem, "orbit", Part.vOrbit);
				Part.fOrbitEnd = PartItem.value("orbit_end", -1.f);
				Part.isFlip = PartItem.value("flip", false);
				Part.fSortOffset = PartItem.value("sort", 0.f);
				Part.fScale = PartItem.value("scale", 1.f);
				Desc.Parts.push_back(Part);
			}
		}
		Desc.isGround = Item.value("ground", false);
		Desc.strSound = Item.value("sound", string());
		f32_t fShake[2] = { Desc.fShakeStrength, Desc.fShakeTime };
		if (Json_ReadRange(Item, "shake", fShake))
		{
			Desc.fShakeStrength = fShake[0];
			Desc.fShakeTime = fShake[1];
		}
		Json_ReadFloat2(Item, "pivot", Desc.vPivot);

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

		/* 로더가 등록한 시트 원본을 복제 (텍스처는 원본과 공유). 같은 표 안에서 같은 시트는 복제본 하나를 같이 쓴다 */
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
			Desc.pSheet = dynamic_pointer_cast<CSpriteSheet>(
				CGameInstance::Get().Clone_Prototype(iSheetLevel, Make_SheetTag(strOwner, Desc.strSheet)));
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
	ordered_json_t Json = ordered_json_t::object();

	for (auto& [strName, Desc] : m_Effects)
	{
		ordered_json_t Item = ordered_json_t::object();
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
		if (!Desc.strSound.empty())
			Item["sound"] = Desc.strSound;

		ordered_json_t Layers = ordered_json_t::array();
		for (auto& Layer : Desc.Layers)
			Layers.push_back({ { "frames", { Layer.iFrameFrom, Layer.iFrameTo } }, { "blend", PASS_NAMES[ETOUI(Layer.ePass)] } });
		if (!Layers.empty())
			Item["layers"] = Layers;

		if (!Desc.Parts.empty())
		{
			ordered_json_t Parts = ordered_json_t::array();
			for (auto& Part : Desc.Parts)
			{
				ordered_json_t PartItem = { { "name", Part.strName } };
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

	return Json_Save(m_strFilePath, Json, 2);
}

const EFFECT_DESC* CEffectTable::Find(const string& strName) const
{
	auto iter = m_Effects.find(strName);

	return m_Effects.end() == iter ? nullptr : &iter->second;
}
