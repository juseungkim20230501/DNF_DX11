#include "FieldData.h"

#include <filesystem>

#include "JsonUtil.h"
#include "Packet.h"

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
	for (auto& Room : Rooms)
	{
		for (auto& Layer : Room.Layers)
			Add(Layer.strSheet);
		for (auto& Object : Room.Objects)
			Add(Object.strSheet);
	}
	for (auto& strSheet : Palette)
		Add(strSheet);
	return Names;
}

vector<string> Client::tagFieldData::Get_MonsterNames() const
{
	vector<string> Names;
	auto Add = [&](const vector<MONSTER_SPAWN>& Spawns) {
		for (auto& Spawn : Spawns)
			if (Names.end() == find(Names.begin(), Names.end(), Spawn.strName))
				Names.push_back(Spawn.strName);
	};
	Add(Monsters);
	for (auto& Room : Rooms)
		Add(Room.Monsters);
	return Names;
}

void Client::tagFieldData::Select_Room(uint32_t iIndex)
{
	if (iIndex >= Rooms.size())
		return;
	iRoom = iIndex;
	static_cast<FIELD_ROOM&>(*this) = Rooms[iIndex];
}

static string Get_FieldPath(LEVEL eLevel)
{
	/* 던전은 던전 선택 창이 고른 파일 (여러 던전이 같은 LEVEL::DUNGEON을 쓴다) */
	const string strFile = LEVEL::DUNGEON == eLevel ? g_tDungeonRequest.strLevelFile : string(Get_LevelName(eLevel));
	return "../Resources/Data/levels/" + strFile + ".json";
}

HRESULT Client::Load_DungeonList(DUNGEON_LIST& Out)
{
	json_t Json;
	if (!Json_Load("../Resources/Data/dungeons.json", Json, false))
		return E_FAIL;

	Out = DUNGEON_LIST{};
	Out.strMap = Json.value("map", string());
	for (auto& Item : Json.value("dungeons", json_t::array()))
		Out.Dungeons.push_back(DUNGEON_ENTRY{ Item.value("name", string()), Item.value("level", string()), Item.value("icon", string()) });

	return S_OK;
}

static void Parse_Room(const json_t& Json, FIELD_ROOM& Out)
{
	Out.fWidth = Json.value("width", Out.fWidth);

	if (Json.contains("layers"))
	{
		Out.Layers.clear();
		for (auto& Item : Json["layers"])
		{
			MAP_LAYER Layer{};
			Layer.strSheet = Item.value("sheet", string());
			f32_t fPos[2] = { Layer.fX, Layer.fY };
			if (Json_ReadRange(Item, "pos", fPos))
			{
				Layer.fX = fPos[0];
				Layer.fY = fPos[1];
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
	Json_ReadArray(Json, "floor", Out.fFloor, 4);

	if (Json.contains("objects"))
	{
		Out.Objects.clear();
		for (auto& Item : Json["objects"])
		{
			MAP_OBJECT Object{};
			Object.strSheet = Item.value("sheet", string());
			f32_t fPos[2] = { Object.fX, Object.fY };
			if (Json_ReadRange(Item, "pos", fPos))
			{
				Object.fX = fPos[0];
				Object.fY = fPos[1];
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
			Object.iClosedFrame = Item.value("closed_frame", -1);
			Object.iOpenFrame = Item.value("open_frame", -1);
			Out.Objects.push_back(Object);
		}
	}

	if (Json.contains("monsters"))
	{
		Out.Monsters.clear();
		for (auto& Item : Json["monsters"])
			Out.Monsters.push_back(MONSTER_SPAWN{ Item.value("name", string()), float3_t(Item["pos"][0], Item["pos"][1], 0.f) });
	}

	f32_t fStart[2] = { Out.vStart.x, Out.vStart.y };
	if (Json_ReadRange(Json, "start", fStart))
		Out.vStart = float3_t(fStart[0], fStart[1], 0.f);

	if (Json.contains("gate"))
		Out.hasGate = Json_ReadArray(Json["gate"], "box", Out.fGateBox, 4);

	Out.strBGM = Json.value("bgm", Out.strBGM);
}

HRESULT Client::Load_FieldData(LEVEL eLevel, FIELD_DATA& Out)
{
	json_t Json;
	if (!Json_Load(Get_FieldPath(eLevel), Json, false))
		return E_FAIL;

	Out = FIELD_DATA{};

	/* 맵·몬스터·게이트 = 방 하나의 값. 방 목록이 없으면 파일 맨 위가 그 방.
	   방 목록이 있으면 각 방은 맨 위 값(배경 레이어·바닥 등)을 물려받고 적힌 키만 바꾼다 (몬스터·게이트·오브젝트는 방마다) */
	FIELD_ROOM Base{};
	Parse_Room(Json, Base);
	if (Json.contains("rooms"))
	{
		for (auto& Item : Json["rooms"])
		{
			FIELD_ROOM Room = Base;
			Room.Monsters.clear();
			Room.Objects.clear();
			Room.hasGate = false;
			Parse_Room(Item, Room);
			Out.Rooms.push_back(std::move(Room));
		}
	}

	/* 한 방 몬스터 수 상한 (Packet.h MAX_NET_MONSTERS 설명) */
	auto Is_TooMany = [](const FIELD_ROOM& Room) { return Room.Monsters.size() > MAX_NET_MONSTERS; };
	if (Is_TooMany(Base) || any_of(Out.Rooms.begin(), Out.Rooms.end(), Is_TooMany))
	{
		MSG_BOX("Too many monsters in one room (MAX_NET_MONSTERS)");
		return E_FAIL;
	}

	if (Out.Rooms.empty())
		static_cast<FIELD_ROOM&>(Out) = Base;
	else
		Out.Select_Room(0);

	Out.isSkillEnabled = Json.value("skills", false);
	const string strInstance = Json.value("instance", string("shared"));
	Out.eInstance = ("private" == strInstance) ? NET_INSTANCE::PRIVATE : ("party" == strInstance) ? NET_INSTANCE::PARTY : NET_INSTANCE::SHARED;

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

	Out.eClearTo = Find_Level(Json.value("clear_to", string()));

	return S_OK;
}

HRESULT Client::Save_FieldMap(LEVEL eLevel, const FIELD_DATA& Data)
{
	/* 다른 키(포탈·몬스터 등)는 손으로 쓴 그대로 남기려고 파일을 다시 읽어서 두 키만 바꾼다 */
	ordered_json_t Json;
	if (!Json_Load(Get_FieldPath(eLevel), Json, false))
		return E_FAIL;

	/* 방이 있으면 지금 방 항목에 쓴다 */
	const bool_t isRoom = !Data.Rooms.empty() && Json.contains("rooms") && Data.iRoom < Json["rooms"].size();
	ordered_json_t& Target = isRoom ? Json["rooms"][Data.iRoom] : Json;

	Target["width"] = Data.fWidth;

	ordered_json_t Layers = ordered_json_t::array();
	for (auto& Layer : Data.Layers)
	{
		ordered_json_t Item;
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
	Target["layers"] = Layers;

	static const char* const pLayerNames[] = { "back", "sort", "front" };
	ordered_json_t Objects = ordered_json_t::array();
	for (auto& Object : Data.Objects)
	{
		ordered_json_t Item;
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
		if (Object.iClosedFrame >= 0)
			Item["closed_frame"] = Object.iClosedFrame;
		if (Object.iOpenFrame >= 0)
			Item["open_frame"] = Object.iOpenFrame;
		Objects.push_back(Item);
	}
	Target["objects"] = Objects;

	return Json_Save(Get_FieldPath(eLevel), Json, 2);
}
