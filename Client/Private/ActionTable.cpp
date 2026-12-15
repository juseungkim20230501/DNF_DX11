#include "ActionTable.h"

#include <fstream>

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

HRESULT CActionTable::Load(const tchar_t* pFilePath)
{
	ifstream File(pFilePath);
	if (!File.is_open())
		return E_FAIL;

	nlohmann::json Json = nlohmann::json::parse(File, nullptr, false);
	if (Json.is_discarded() || !Json.is_object())
		return E_FAIL;

	m_strFilePath = pFilePath;
	m_Actions.clear();
	m_SkillList.clear();

	for (auto& [strName, Item] : Json.items())
	{
		ACTION_DESC Desc{};
		Desc.strClip = Item.value("clip", strName);
		Desc.strNext = Item.value("next", string());
		Desc.strThen = Item.value("then", string());
		if (Item.contains("buff") && Item["buff"].is_object())
		{
			Desc.tBuff.strName = Item["buff"].value("name", string());
			Desc.tBuff.fTime = Item["buff"].value("time", 10.f);
			Desc.tBuff.strIcon = Item["buff"].value("icon", string());
			Desc.tBuff.iMax = Item["buff"].value("max", 1u);
			Desc.tBuff.fGrow = Item["buff"].value("grow", 0.f);
			Desc.tBuff.iIconStep = Item["buff"].value("icon_step", 1u);
		}
		Desc.isSkill = Item.value("skill", false);
		Desc.isAir = Item.value("air", false);
		Desc.fCooldown = Item.value("cooldown", 0.f);
		Desc.iIcon = Item.value("icon", -1);
		Desc.fMoveSpeed = Item.value("move", 0.f);
		Desc.fJumpPower = Item.value("jump", 0.f);
		Desc.isSuperArmor = Item.value("superarmor", false);

		if (Item.contains("cancel") && Item["cancel"].is_object())
		{
			for (uint32_t i = 0; i < ETOUI(CANCEL::END); ++i)
				Desc.iCancelFrom[i] = Item["cancel"].value(CANCEL_NAMES[i], -1);
		}

		if (Item.contains("hits") && Item["hits"].is_array())
		{
			for (auto& HitItem : Item["hits"])
			{
				HIT_DESC Hit{};
				if (HitItem.contains("frames"))	{ Hit.iFrameFrom = HitItem["frames"][0];	Hit.iFrameTo = HitItem["frames"][1]; }
				if (HitItem.contains("x"))		{ Hit.fX[0] = HitItem["x"][0];				Hit.fX[1] = HitItem["x"][1]; }
				if (HitItem.contains("z"))		{ Hit.fZ[0] = HitItem["z"][0];				Hit.fZ[1] = HitItem["z"][1]; }
				Hit.fDepth = HitItem.value("depth", Hit.fDepth);
				Hit.fStun = HitItem.value("stun", Hit.fStun);
				Hit.fHitStop = HitItem.value("hitstop", Hit.fHitStop);
				Hit.fPush = HitItem.value("push", Hit.fPush);
				Hit.fLaunch = HitItem.value("launch", Hit.fLaunch);
				Hit.iDamage = HitItem.value("damage", Hit.iDamage);
				Hit.eShape = HitItem.value("shape", string("box")) == "ellipse" ? HIT_SHAPE::ELLIPSE : HIT_SHAPE::BOX;
				Hit.fFreeze = HitItem.value("freeze", 0.f);
				Hit.fHold = HitItem.value("hold", 0.f);
				Hit.fHoldHeight = HitItem.value("hold_height", 80.f);
				Hit.isSuperHold = HitItem.value("superhold", false);
				Hit.strFreezeEffect = HitItem.value("freeze_effect", string());
				Hit.fBlackout = HitItem.value("blackout", 0.f);
				Hit.fInterval = HitItem.value("interval", 0.f);
				if (HitItem.contains("hit_fx"))
				{
					if (HitItem["hit_fx"].is_string())
						Hit.HitFx.push_back(HitItem["hit_fx"].get<string>());
					else if (HitItem["hit_fx"].is_array())
						for (auto& Fx : HitItem["hit_fx"])
							if (Fx.is_string())
								Hit.HitFx.push_back(Fx.get<string>());
				}
				Desc.Hits.push_back(Hit);
			}
		}

		for (auto& [pKey, pList] : { pair<const char*, vector<EFFECT_REF>*>{ "effects", &Desc.Effects }, { "projectiles", &Desc.Projectiles } })
		{
			if (!Item.contains(pKey) || !Item[pKey].is_array())
				continue;
			for (auto& EffectItem : Item[pKey])
				pList->push_back(EFFECT_REF{ EffectItem.value("name", string()), EffectItem.value("frame", 0), EffectItem.value("delay", 0.f), EffectItem.value("buff", string()) });
		}

		if (Item.contains("projectile") && Item["projectile"].is_object())
		{
			auto& ProjItem = Item["projectile"];
			Desc.tProjectile.strEffect = ProjItem.value("effect", strName);
			Desc.tProjectile.fSpeed = ProjItem.value("speed", 0.f);
			Desc.tProjectile.fLife = ProjItem.value("life", 1.f);
			Desc.tProjectile.fContactSpeed = ProjItem.value("contact_speed", -1.f);
			Desc.tProjectile.fContactLife = ProjItem.value("contact_life", -1.f);
			Desc.tProjectile.strEnd = ProjItem.value("end", string());
		}

		if (Item.contains("charge") && Item["charge"].is_object())
		{
			Desc.strChargeRelease = Item["charge"].value("release", string());
			Desc.fChargeMax = Item["charge"].value("max", 1.f);
		}

		if (Desc.isSkill)
			m_SkillList.push_back(strName);

		m_Actions.emplace(strName, Desc);
	}

	return S_OK;
}

HRESULT CActionTable::Save() const
{
	/* 기본값과 같은 항목은 빼고 쓴다 (사람이 읽기 쉬운 JSON 유지) */
	nlohmann::ordered_json Json = nlohmann::ordered_json::object();

	for (auto& [strName, Desc] : m_Actions)
	{
		nlohmann::ordered_json Item = nlohmann::ordered_json::object();
		Item["clip"] = Desc.strClip;
		if (!Desc.strNext.empty())		Item["next"] = Desc.strNext;
		if (!Desc.strThen.empty())		Item["then"] = Desc.strThen;
		if (!Desc.tBuff.strName.empty())
			Item["buff"] = { { "name", Desc.tBuff.strName }, { "time", Desc.tBuff.fTime }, { "icon", Desc.tBuff.strIcon }, { "max", Desc.tBuff.iMax }, { "grow", Desc.tBuff.fGrow }, { "icon_step", Desc.tBuff.iIconStep } };
		if (Desc.isSkill)				Item["skill"] = true;
		if (Desc.isAir)					Item["air"] = true;
		if (0.f != Desc.fCooldown)		Item["cooldown"] = Desc.fCooldown;
		if (Desc.iIcon >= 0)			Item["icon"] = Desc.iIcon;
		if (0.f != Desc.fMoveSpeed)		Item["move"] = Desc.fMoveSpeed;
		if (0.f != Desc.fJumpPower)		Item["jump"] = Desc.fJumpPower;
		if (Desc.isSuperArmor)			Item["superarmor"] = true;

		nlohmann::ordered_json Cancel = nlohmann::ordered_json::object();
		for (uint32_t i = 0; i < ETOUI(CANCEL::END); ++i)
		{
			if (Desc.iCancelFrom[i] >= 0)
				Cancel[CANCEL_NAMES[i]] = Desc.iCancelFrom[i];
		}
		if (!Cancel.empty())
			Item["cancel"] = Cancel;

		if (!Desc.Hits.empty())
		{
			nlohmann::ordered_json Hits = nlohmann::ordered_json::array();
			for (auto& Hit : Desc.Hits)
			{
				nlohmann::ordered_json HitItem = nlohmann::ordered_json::object();
				HitItem["frames"] = { Hit.iFrameFrom, Hit.iFrameTo };
				HitItem["x"] = { Hit.fX[0], Hit.fX[1] };
				HitItem["z"] = { Hit.fZ[0], Hit.fZ[1] };
				HitItem["depth"] = Hit.fDepth;
				HitItem["stun"] = Hit.fStun;
				HitItem["hitstop"] = Hit.fHitStop;
				if (0.f != Hit.fPush)	HitItem["push"] = Hit.fPush;
				if (0.f != Hit.fLaunch)	HitItem["launch"] = Hit.fLaunch;
				if (0 != Hit.iDamage)	HitItem["damage"] = Hit.iDamage;
				if (HIT_SHAPE::ELLIPSE == Hit.eShape)	HitItem["shape"] = "ellipse";
				if (0.f != Hit.fFreeze)	HitItem["freeze"] = Hit.fFreeze;
				if (0.f != Hit.fHold)		{ HitItem["hold"] = Hit.fHold; HitItem["hold_height"] = Hit.fHoldHeight; }
				if (Hit.isSuperHold)		HitItem["superhold"] = true;
				if (!Hit.strFreezeEffect.empty())	HitItem["freeze_effect"] = Hit.strFreezeEffect;
				if (0.f != Hit.fBlackout)	HitItem["blackout"] = Hit.fBlackout;
				if (0.f != Hit.fInterval)	HitItem["interval"] = Hit.fInterval;
				if (!Hit.HitFx.empty())	HitItem["hit_fx"] = Hit.HitFx;
				Hits.push_back(HitItem);
			}
			Item["hits"] = Hits;
		}

		for (auto& [pKey, pList] : { pair<const char*, const vector<EFFECT_REF>*>{ "effects", &Desc.Effects }, { "projectiles", &Desc.Projectiles } })
		{
			if (pList->empty())
				continue;
			nlohmann::ordered_json Effects = nlohmann::ordered_json::array();
			for (auto& Effect : *pList)
			{
				nlohmann::ordered_json EffectItem = { { "name", Effect.strName }, { "frame", Effect.iFrame } };
				if (0.f != Effect.fDelay)
					EffectItem["delay"] = Effect.fDelay;
				if (!Effect.strBuff.empty())
					EffectItem["buff"] = Effect.strBuff;
				Effects.push_back(EffectItem);
			}
			Item[pKey] = Effects;
		}

		if (!Desc.tProjectile.strEffect.empty())
			Item["projectile"] = { { "effect", Desc.tProjectile.strEffect }, { "speed", Desc.tProjectile.fSpeed }, { "life", Desc.tProjectile.fLife } };
			if (Desc.tProjectile.fContactSpeed >= 0.f)	Item["projectile"]["contact_speed"] = Desc.tProjectile.fContactSpeed;
			if (Desc.tProjectile.fContactLife >= 0.f)	Item["projectile"]["contact_life"] = Desc.tProjectile.fContactLife;
			if (!Desc.tProjectile.strEnd.empty())		Item["projectile"]["end"] = Desc.tProjectile.strEnd;

		if (!Desc.strChargeRelease.empty())
			Item["charge"] = { { "release", Desc.strChargeRelease }, { "max", Desc.fChargeMax } };

		Json[strName] = Item;
	}

	ofstream File(m_strFilePath);
	if (!File.is_open())
		return E_FAIL;

	File << Json.dump(2);

	return S_OK;
}

const ACTION_DESC* CActionTable::Find(const string& strName) const
{
	auto iter = m_Actions.find(strName);

	return m_Actions.end() == iter ? nullptr : &iter->second;
}
