#include "parameters.h"

namespace engine
{
bool Parameters::load(Json::Value& json)
{
	auto memberNames = json.getMemberNames();

	for (auto& paramName : memberNames)
	{
		Parameter p;
		auto paramJson = json[paramName];
		p.type = Parameter::Type::String;

		switch (paramJson.type())
		{
		case Json::ValueType::intValue:
		case Json::ValueType::uintValue:
			p.type = Parameter::Type::Int;
			p.value.intVal = paramJson.asInt();
			break;
		case Json::ValueType::booleanValue:
			p.type = Parameter::Type::Bool;
			p.value.boolVal = paramJson.asBool();
			break;
		case Json::ValueType::realValue:
			p.type = Parameter::Type::Float;
			p.value.floatVal = paramJson.asFloat();
			break;
		case Json::ValueType::stringValue:
			p.type = Parameter::Type::String;
			p.stringVal = paramJson.asString();
			break;
		default:
			break;
		}

		parameters.insert(std::make_pair(paramName, p));
	}

	return true;
}

int Parameters::getInt(const std::string& name, int defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;

	if (iter->second.type == Parameter::Type::Int)
		return iter->second.value.intVal;

	if (iter->second.type == Parameter::Type::Float)
		return (int)iter->second.value.floatVal;

	if (iter->second.type == Parameter::Type::Bool)
		return iter->second.value.boolVal ? 1 : 0;

	return defaultValue;
}

bool Parameters::getBool(const std::string& name, bool defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;

	if (iter->second.type == Parameter::Type::Bool)
		return iter->second.value.boolVal;

	if (iter->second.type == Parameter::Type::Int)
		return iter->second.value.intVal != 0;

	if (iter->second.type == Parameter::Type::Float)
		return iter->second.value.floatVal != 0.0f;

	return defaultValue;
}

f32 Parameters::getFloat(const std::string& name, f32 defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;

	if (iter->second.type == Parameter::Type::Float)
		return iter->second.value.floatVal;

	if (iter->second.type == Parameter::Type::Int)
		return (f32)iter->second.value.intVal;

	if (iter->second.type == Parameter::Type::Bool)
		return iter->second.value.boolVal ? 1.0f : 0.0f;

	return defaultValue;
}

std::string Parameters::getString(const std::string& name, const std::string& defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;

	if (iter->second.type == Parameter::Type::String)
		return iter->second.stringVal;

	return defaultValue;
}

Vec2 Parameters::getVec2(const std::string& name, const Vec2& defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;
	if (iter->second.type != Parameter::Type::String) return defaultValue;

	if (!iter->second.wasParsed)
	{
		iter->second.vec2Val.parse(iter->second.stringVal);
		iter->second.wasParsed = true;
	}

	return iter->second.vec2Val;
}

Color Parameters::getColor(const std::string& name, const Color& defaultValue)
{
	auto iter = parameters.find(name);
	if (iter == parameters.end()) return defaultValue;
	if (iter->second.type != Parameter::Type::String) return defaultValue;

	if (!iter->second.wasParsed)
	{
		iter->second.colorVal.parse(iter->second.stringVal);
		iter->second.wasParsed = true;
	}

	return iter->second.colorVal;
}

}
