#include "weapon_resource.h"
#include "resource_loader.h"

namespace engine
{
bool WeaponResource::load(Json::Value& json)
{
	script = loader->loadScript(json.get("script", "").asString());
	auto projectileUnitPath = json.get("projectileUnit", "").asString();
	projectileUnit = projectileUnitPath.empty() ? nullptr : loader->loadUnit(projectileUnitPath);
	params.fireDamage = json.get("fireDamage", params.fireDamage).asFloat();
	params.hasFireDamage = json.isMember("fireDamage");
	params.beamWidth = json.get("beamWidth", params.beamWidth).asFloat();
	auto beamBodyTypeStr = json.get("beamBodyType", "Repeat").asString();
	if (beamBodyTypeStr == "Repeat") params.beamBodyType = BeamBodyType::Repeat;
	if (beamBodyTypeStr == "Stretch") params.beamBodyType = BeamBodyType::Stretch;
	params.beamAnimSpeed = json.get("beamAnimSpeed", params.beamAnimSpeed).asFloat();
	params.beamWidthAnimEasing = Easing::getTypeFromString(json.get("beamWidthAnimEasing", "inLinear").asString());
	params.fireRate = json.get("fireRate", params.fireRate).asFloat();
	params.fireRays = json.get("fireRays", params.fireRays).asInt();
	params.fireRaysAngle = json.get("fireRaysAngle", params.fireRaysAngle).asFloat();
	params.direction.parse(json.get("direction", params.direction.toString()).asString());
	params.fireRaysRotationSpeed = json.get("fireRaysRotationSpeed", params.fireRaysRotationSpeed).asFloat();
	params.initialProjectileSpeed = json.get("initialProjectileSpeed", params.initialProjectileSpeed).asFloat();
	params.projectileAcceleration = json.get("projectileAcceleration", params.projectileAcceleration).asFloat();
	params.minProjectileSpeed = json.get("minProjectileSpeed", params.minProjectileSpeed).asFloat();
	params.maxProjectileSpeed = json.get("maxProjectileSpeed", params.maxProjectileSpeed).asFloat();
	params.offset.parse(json.get("offset", "0 0").asString());
	params.position.parse(json.get("position", "0 0").asString());
	params.offsetRadius = json.get("offsetRadius", 0.0f).asFloat();
	params.spawnLayerOffset = json.get("spawnLayerOffset", -1).asInt();
	params.activeTime = json.get("activeTime", 0.0f).asFloat();
	params.pauseDelay = json.get("pauseDelay", 0.0f).asFloat();
	params.autoAim = json.get("autoAim", params.autoAim).asBool();

	auto fireSoundPath = json.get("fireSound", "").asString();

	if (!fireSoundPath.empty())
	{
		fireSound = loader->loadSound(fireSoundPath);
	}

	auto beamFireEndSoundPath = json.get("beamFireEndSound", "").asString();

	if (!beamFireEndSoundPath.empty())
	{
		beamFireEndSound = loader->loadSound(beamFireEndSoundPath);
	}

	auto typeStr = json.get("type", "Projectile").asString();
	auto rotTypeStr = json.get("rotationType", "custom").asString();

	if (typeStr == "Projectile") params.type = Type::Projectile;
	else if (typeStr == "Beam") params.type = Type::Beam;

	if (params.type == Type::Projectile && !projectileUnit)
	{
		LOG_ERROR("Weapon '{}': projectile weapon has no valid projectileUnit", path);
		return false;
	}

	if (params.type == Type::Beam)
	{
		auto loadBeamSprite = [&](const char* key) -> SpriteResource*
		{
			auto spritePath = json.get(key, "").asString();
			return spritePath.empty() ? nullptr : loader->loadSprite(spritePath);
		};

		beamBeginSprite = loadBeamSprite("beamBeginSprite");
		beamEndSprite = loadBeamSprite("beamEndSprite");
		beamBodySprite = loadBeamSprite("beamBodySprite");

		if (!beamBeginSprite || !beamEndSprite || !beamBodySprite)
		{
			LOG_ERROR("Weapon '{}': beam weapon is missing beam sprites", path);
			return false;
		}
	}

	if (rotTypeStr == "Custom") params.rotationType = RotationType::Custom;
	if (rotTypeStr == "PingPong") params.rotationType = RotationType::PingPong;
	if (rotTypeStr == "EasedPingPong") params.rotationType = RotationType::EasedPingPong;
	if (rotTypeStr == "Rewind") params.rotationType = RotationType::Rewind;

	return true;
}

void WeaponResource::unload()
{
}

}
