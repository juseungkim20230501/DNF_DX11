#include "FieldData.h"

#include <fstream>
#include <filesystem>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

const char* Client::Get_LevelName(LEVEL eLevel)
{
	switch (eLevel)
	{
	case LEVEL::SERIA:		return "seria";
	case LEVEL::ELVENGARD:	return "elvengard";
	case LEVEL::DUNGEON:	return "dungeon";
	default:				return "";
	}
}

LEVEL Client::Find_Level(const string& strName)
{
	for (LEVEL eLevel : { LEVEL::SERIA, LEVEL::ELVENGARD, LEVEL::DUNGEON })
	{
		if (strName == Get_LevelName(eLevel))
			return eLevel;
	}
	return LEVEL::END;
}

bool_t Client::Is_FieldLevel(LEVEL eLevel)
{
	return LEVEL::SERIA == eLevel || LEVEL::ELVENGARD == eLevel || LEVEL::DUNGEON == eLevel;
}

float3_t Client::tagFieldData::Get_Spawn(LEVEL ePrevLevel) const
{
	auto iter = Spawns.find(Get_LevelName(ePrevLevel));
	if (Spawns.end() == iter)
		iter = Spawns.find("default");

	return Spawns.end() == iter ? float3_t(640.f, 510.f, 0.f) : iter->second;
}

vector<string> Client::tagFieldData::Get_SheetNames() const
{
	vector<string> Names;
	auto Add = [&](const string& strSheet) {
		if (!strSheet.empty() && Names.end() == find(Names.begin(), Names.end(), strSheet))
			Names.push_back(strSheet);
	};
	for (auto& Layer : Layers)
		Add(Layer.strSheet);
	for (auto& Object : Objects)
		Add(Object.strSheet);
	for (auto& strSheet : Palette)
		Add(strSheet);
	return Names;
}

vector<string> Client::tagFieldData::Get_MonsterNames() const
{
	vector<string> Names;
	for (auto& Spawn : Monsters)
	{
		if (Names.end() == find(Names.begin(), Names.end(), Spawn.strName))
			Names.push_back(Spawn.strName);
	}
	return Names;
}

static string Get_FieldPath(LEVEL eLevel)
{
	/* 던전은 던전 선택 창이 고른 파일 (여러 던전이 같은 LEVEL::DUNGEON을 쓴다) */
	const string strFile = LEVEL::DUNGEON == eLevel ? g_tDungeonRequest.strLevelFile : string(Get_LevelName(eLevel));
	return "../Resources/Data/levels/" + strFile + ".json";
}

HRESULT Client::Load_DungeonList(DUNGEON_LIST& Out)
{
	ifstream File("../Resources/Data/dungeons.json");
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return E_FAIL;

	Out = DUNGEON_LIST{};
	Out.strMap = Json.value("map", string());
	for (auto& Item : Json.value("dungeons", nlohmann::json::array()))
		Out.Dungeons.push_back(DUNGEON_ENTRY{ Item.value("name", string()), Item.value("level", string()), Item.value("icon", string()) });

	return S_OK;
}

HRESULT Client::Load_FieldData(LEVEL eLevel, FIELD_DATA& Out)
{
	ifstream File(Get_FieldPath(eLevel));
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded())
		return E_FAIL;

	Out = FIELD_DATA{};
	Out.fWidth = Json.value("width", 1280.f);

	if (Json.contains("layers"))
	{
		for (auto& Item : Json["layers"])
		{
			MAP_LAYER Layer{};
			Layer.strSheet = Item.value("sheet", string());
			if (Item.contains("pos"))
			{
				Layer.fX = Item["pos"][0];
				Layer.fY = Item["pos"][1];
			}
			Layer.fStep = Item.value("step", 0.f);
			Layer.iCount = Item.value("count", 0u);
			if (Item.contains("frames"))
				Layer.Frames = Item["frames"].get<vector<uint32_t>>();
			if (Layer.Frames.empty())
				Layer.Frames = { 0 };
			Layer.fParallax = Item.value("parallax", 1.f);
			Layer.isAdditive = "add" == Item.value("blend", string());
			Out.Layers.push_back(Layer);
		}
	}
	if (Json.contains("floor") && 4 == Json["floor"].size())
	{
		for (uint32_t i = 0; i < 4; ++i)
			Out.fFloor[i] = Json["floor"][i];
	}
	Out.isSkillEnabled = Json.value("skills", false);
	const string strInstance = Json.value("instance", string("shared"));
	Out.eInstance = ("private" == strInstance) ? NET_INSTANCE::PRIVATE : ("party" == strInstance) ? NET_INSTANCE::PARTY : NET_INSTANCE::SHARED;

	if (Json.contains("objects"))
	{
		for (auto& Item : Json["objects"])
		{
			MAP_OBJECT Object{};
			Object.strSheet = Item.value("sheet", string());
			if (Item.contains("pos"))
			{
				Object.fX = Item["pos"][0];
				Object.fY = Item["pos"][1];
			}
			Object.iFrame = Item.value("frame", 0);
			if (Item.contains("anim"))
			{
				Object.iAnimStart = Item["anim"][0];
				Object.iAnimEnd = Item["anim"][1];
			}
			Object.fFps = Item.value("fps", 10.f);
			Object.isAdditive = "add" == Item.value("blend", string());
			const string strLayer = Item.value("layer", string("back"));
			Object.eLayer = "sort" == strLayer ? MAP_OBJECT::LAYER::SORT : "front" == strLayer ? MAP_OBJECT::LAYER::FRONT : MAP_OBJECT::LAYER::BACK;
			Object.fSortY = Item.value("sort_y", -1.f);
			Out.Objects.push_back(Object);
		}
	}

	/* 팔레트: 폴더 안 .png 중 같은 이름 .json이 있는 것 (아틀라스) */
	const string strPalette = Json.value("palette", string());
	if (!strPalette.empty())
	{
		error_code ErrorCode;
		for (auto& Entry : filesystem::directory_iterator("../Resources/Sprites/maps/" + strPalette, ErrorCode))
		{
			const filesystem::path& Path = Entry.path();
			if (".png" == Path.extension() && filesystem::exists(filesystem::path(Path).replace_extension(".json")))
				Out.Palette.push_back(strPalette + "/" + Path.stem().string());
		}
		sort(Out.Palette.begin(), Out.Palette.end());
	}

	if (Json.contains("spawns"))
	{
		for (auto& [strKey, Pos] : Json["spawns"].items())
			Out.Spawns[strKey] = float3_t(Pos[0], Pos[1], 0.f);
	}

	if (Json.contains("portals"))
	{
		for (auto& Item : Json["portals"])
		{
			PORTAL_DESC Portal{};
			for (uint32_t i = 0; i < 4; ++i)
				Portal.fBox[i] = Item["box"][i];
			Portal.eTo = Find_Level(Item.value("to", string()));
			Portal.strUI = Item.value("ui", string());
			Out.Portals.push_back(Portal);
		}
	}

	if (Json.contains("monsters"))
	{
		for (auto& Item : Json["monsters"])
			Out.Monsters.push_back(MONSTER_SPAWN{ Item.value("name", string()), float3_t(Item["pos"][0], Item["pos"][1], 0.f) });
	}

	Out.eClearTo = Find_Level(Json.value("clear_to", string()));

	return S_OK;
}

HRESULT Client::Save_FieldMap(LEVEL eLevel, const FIELD_DATA& Data)
{
	/* 다른 키(포탈·몬스터 등)는 손으로 쓴 그대로 남기려고 파일을 다시 읽어서 두 키만 바꾼다 */
	nlohmann::ordered_json Json;
	{
		ifstream File(Get_FieldPath(eLevel));
		if (!File.is_open())
			return E_FAIL;
		Json = nlohmann::ordered_json::parse(File, nullptr, false);
		if (Json.is_discarded())
			return E_FAIL;
	}

	Json["width"] = Data.fWidth;

	nlohmann::ordered_json Layers = nlohmann::ordered_json::array();
	for (auto& Layer : Data.Layers)
	{
		nlohmann::ordered_json Item;
		Item["sheet"] = Layer.strSheet;
		Item["pos"] = { Layer.fX, Layer.fY };
		if (Layer.fStep > 0.f)
			Item["step"] = Layer.fStep;
		if (Layer.iCount > 0)
			Item["count"] = Layer.iCount;
		if (!(1 == Layer.Frames.size() && 0 == Layer.Frames[0]))
			Item["frames"] = Layer.Frames;
		if (1.f != Layer.fParallax)
			Item["parallax"] = Layer.fParallax;
		if (Layer.isAdditive)
			Item["blend"] = "add";
		Layers.push_back(Item);
	}
	Json["layers"] = Layers;

	static const char* const pLayerNames[] = { "back", "sort", "front" };
	nlohmann::ordered_json Objects = nlohmann::ordered_json::array();
	for (auto& Object : Data.Objects)
	{
		nlohmann::ordered_json Item;
		Item["sheet"] = Object.strSheet;
		Item["pos"] = { roundf(Object.fX), roundf(Object.fY) };
		if (0 != Object.iFrame)
			Item["frame"] = Object.iFrame;
		if (Object.iAnimStart >= 0)
		{
			Item["anim"] = { Object.iAnimStart, Object.iAnimEnd };
			Item["fps"] = Object.fFps;
		}
		if (Object.isAdditive)
			Item["blend"] = "add";
		if (MAP_OBJECT::LAYER::BACK != Object.eLayer)
			Item["layer"] = pLayerNames[ETOUI(Object.eLayer)];
		if (MAP_OBJECT::LAYER::SORT == Object.eLayer && Object.fSortY >= 0.f)
			Item["sort_y"] = Object.fSortY;
		Objects.push_back(Item);
	}
	Json["objects"] = Objects;

	ofstream File(Get_FieldPath(eLevel));
	if (!File.is_open())
		return E_FAIL;
	File << Json.dump(2);

	return S_OK;
}
