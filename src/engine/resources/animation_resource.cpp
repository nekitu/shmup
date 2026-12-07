#include "animation_resource.h"
#include "animation.h"
#include <algorithm>

namespace engine
{
bool AnimationResource::load(Json::Value& json)
{
	speed = json.get("speed", speed).asFloat();
	auto tracksJson = json.get("tracks", Json::Value());
	auto modeStr = json.get("loopMode", "None").asString();
	repeat = json.get("repeat", repeat).asInt();

	if (modeStr == "None") loopMode = AnimationLoopMode::None;
	if (modeStr == "Normal") loopMode = AnimationLoopMode::Normal;
	if (modeStr == "Reversed") loopMode = AnimationLoopMode::Reversed;
	if (modeStr == "PingPong") loopMode = AnimationLoopMode::PingPong;

	for (u32 i = 0, iCount = tracksJson.getMemberNames().size(); i < iCount; i++)
	{
		auto track = new AnimationTrack();
		auto keyType = tracksJson.getMemberNames()[i];
		auto trackJson = tracksJson.get(keyType, Json::Value(Json::ValueType::objectValue));
		auto trackType = AnimationTrackType::Unknown;

		if (keyType == "PositionX") trackType = AnimationTrackType::PositionX;
		if (keyType == "PositionY") trackType = AnimationTrackType::PositionY;
		if (keyType == "ScaleX") trackType = AnimationTrackType::ScaleX;
		if (keyType == "ScaleY") trackType = AnimationTrackType::ScaleY;
		if (keyType == "UniformScale") trackType = AnimationTrackType::UniformScale;
		if (keyType == "VerticalFlip") trackType = AnimationTrackType::VerticalFlip;
		if (keyType == "HorizontalFlip") trackType = AnimationTrackType::HorizontalFlip;
		if (keyType == "Rotation") trackType = AnimationTrackType::Rotation;
		if (keyType == "Visible") trackType = AnimationTrackType::Visible;
		if (keyType == "Shadow") trackType = AnimationTrackType::Shadow;
		if (keyType == "ShadowOffsetX") trackType = AnimationTrackType::ShadowOffsetX;
		if (keyType == "ShadowOffsetY") trackType = AnimationTrackType::ShadowOffsetY;
		if (keyType == "ShadowScaleX") trackType = AnimationTrackType::ShadowScaleX;
		if (keyType == "ShadowScaleY") trackType = AnimationTrackType::ShadowScaleY;
		if (keyType == "ShadowUniformScale") trackType = AnimationTrackType::ShadowUniformScale;
		if (keyType == "ColorR") trackType = AnimationTrackType::ColorR;
		if (keyType == "ColorG") trackType = AnimationTrackType::ColorG;
		if (keyType == "ColorB") trackType = AnimationTrackType::ColorB;
		if (keyType == "ColorA") trackType = AnimationTrackType::ColorA;
		if (keyType == "ColorMode") trackType = AnimationTrackType::ColorMode;
		if (keyType == "AnimationFrame") trackType = AnimationTrackType::AnimationFrame;
		if (keyType == "AnimationPlay") trackType = AnimationTrackType::AnimationPlay;
		if (keyType == "AnimationPause") trackType = AnimationTrackType::AnimationPause;
		if (keyType == "AnimationChange") trackType = AnimationTrackType::AnimationChange;

		track->type = trackType;
		modeStr = trackJson.get("loopMode", "None").asString();

		if (modeStr == "None") track->loopMode = AnimationLoopMode::None;
		if (modeStr == "Normal") track->loopMode = AnimationLoopMode::Normal;
		if (modeStr == "Reversed") track->loopMode = AnimationLoopMode::Reversed;
		if (modeStr == "PingPong") track->loopMode = AnimationLoopMode::PingPong;

		track->repeat = trackJson.get("repeat", 0).asInt();

		auto keysJson = trackJson.get("keys", Json::Value(Json::ValueType::arrayValue));

		for (auto& keyJson : keysJson)
		{
			AnimationKey key;

			key.time = keyJson.get("time", 0.0f).asFloat();

			auto typeJson = keyJson.get("type", "Auto");

			if (typeJson.isString())
			{
				auto typeStr = typeJson.asString();

				if (typeStr == "Linear") key.type = AnimationKey::Type::Linear;
				else if (typeStr == "Spline" || typeStr == "Hermite") key.type = AnimationKey::Type::Spline;
			}
			else
				key.type = (AnimationKey::Type)typeJson.asInt();

			key.value = keyJson.get("value", 0.0f).asFloat();
			key.tangentA = keyJson.get("tangentA", 0.0f).asFloat();
			key.tangentB = keyJson.get("tangentB", 0.0f).asFloat();
			key.strValue = keyJson.get("strValue", "").asString();
			key.easeType = Easing::getTypeFromString(keyJson.get("easeType", "inOutLinear").asString());
			key.triggerEvent = keyJson.get("triggerEvent", false).asBool();
			key.eventName = keyJson.get("eventName", "").asString();

			// if we dont specify trigger event bool, then we know we want to trigger it by default
			if (!key.eventName.empty() && !keyJson.isMember("triggerEvent"))
				key.triggerEvent = true;
			track->keys.push_back(key);
		}

		track->computeTotalTime();
		track->computeTangents();

		if (totalTime < track->endTime)
		{
			totalTime = track->endTime;
		}

		tracks[trackType] = track;
	}

	return true;
}

void AnimationTrack::computeTangents()
{
	i32 keyCount = (i32)keys.size();

	if (keyCount < 2)
		return;

	for (i32 i = 0; i < keyCount; i++)
	{
		auto& key = keys[i];

		if (key.type != AnimationKey::Type::Auto)
			continue;

		// flat tangents at the ends so the track eases in and out
		if (i == 0 || i == keyCount - 1)
		{
			key.tangentA = key.tangentB = 0;
			continue;
		}

		auto& prevKey = keys[i - 1];
		auto& nextKey = keys[i + 1];
		f32 deltaTime = nextKey.time - prevKey.time;

		if (deltaTime > 0)
			key.tangentA = key.tangentB = (nextKey.value - prevKey.value) / deltaTime;
	}
}

void AnimationResource::unload()
{
	for (auto& track : tracks)
	{
		delete track.second;
	}

	totalTime = 0;
	speed = 1.0f;
	repeat = 0;
	loopMode = AnimationLoopMode::Normal;
	tracks.clear();
}

bool AnimationResource::hasTrack(AnimationTrackType trackType)
{
	auto iter = tracks.find(trackType);

	if (iter == tracks.end()) return false;
	if (iter->second->keys.size() == 0) return false;

	return true;
}

}
