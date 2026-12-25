#include "unit.h"
#include "utils.h"
#include "sprite.h"
#include "resources/sprite_resource.h"
#include "graphics.h"
#include "game.h"
#include "image_atlas.h"
#include "animation.h"
#include "weapon.h"
#include <algorithm>
#include "resources/script_resource.h"
#include "resource_loader.h"
#include "resources/weapon_resource.h"
#include "resources/sound_resource.h"

namespace engine
{
u64 Unit::lastId = 1;

Unit::Unit()
{
	id = lastId++;
}

Unit::~Unit()
{
	reset();
}

void Unit::reset()
{
	for (auto& spr : sprites) delete spr;

	for (auto& sprAnimPair : spriteAnimations)
	{
		for (auto& sprAnim : sprAnimPair.second)
		{
			delete sprAnim.second;
		}
	}

	for (auto& wpn : weapons) delete wpn.second;

	for (auto& ctrl : controllers)
	{
		delete ctrl.second;
	}

	controllers.clear();
	spriteAnimations.clear();
	sprites.clear();
	renderSprites.clear();
	weapons.clear();
	triggeredStages.clear();
	deleteSpritesQueue.clear();
	root = nullptr;
	currentStage = nullptr;
	unitResource = nullptr;
	delete scriptClass;
	scriptClass = nullptr;
	deleteMeNow = false;
	age = 0;
	spriteAnimationMap = nullptr;
	appeared = false;
	stageIndex = 0;
}

void Unit::onAnimationEvent(struct Sprite* sprite, const std::string& eventName)
{
	if (sprite)
	{
		CALL_LUA_FUNC("onAnimationEvent", sprite, eventName);

		for (auto& ctrl : controllers)
		{
			CALL_LUA_FUNC2(ctrl.second, "onAnimationEvent", sprite, eventName);
		}
	}
}

void Unit::copyFrom(Unit* other)
{
	reset();
	layerIndex = other->layerIndex;
	name = other->name;
	currentAnimationName = other->currentAnimationName;
	boundingBox = other->boundingBox;
	visible = other->visible;
	appeared = other->appeared;
	speed = other->speed;
	health = other->health;
	maxHealth = other->maxHealth;
	age = other->age;
	stageIndex = other->stageIndex;
	collide = other->collide;
	shadow = other->shadow;
	unitResource = other->unitResource;
	deleteMeNow = other->deleteMeNow;

	// map from other unit to new sprites
	std::map<Sprite*, Sprite*> spriteMap;

	// copy sprites
	for (auto& otherSpr : other->sprites)
	{
		auto spr = new Sprite();

		spr->copyFrom(otherSpr);
		spr->unit = this;
		sprites.push_back(spr);
		spriteMap[otherSpr] = spr;
	}

	root = spriteMap[other->root];

	// if no root specified, use first sprite as root
	if (!root && sprites.size())
	{
		root = sprites[0];
	}

	if (other->root)
	{
		root->position = other->root->position;
		root->scale = other->root->scale;
		root->rotation = other->root->rotation;
		root->verticalFlip = other->root->verticalFlip;
		root->horizontalFlip = other->root->horizontalFlip;
	}

	for (auto& otherSpr : other->sprites)
	{
		Sprite* spr = spriteMap[otherSpr];

		spr->parent = otherSpr->parent ? spriteMap[otherSpr->parent] : nullptr;
	}

	if (root)
		root->parent = nullptr;

	buildSpriteHierarchy();

	// copy sprite animations
	for (auto& spriteAnim : other->spriteAnimations)
	{
		auto& animName = spriteAnim.first;
		auto& animMap = spriteAnim.second;

		spriteAnimations[animName] = SpriteAnimationMap();
		auto& crtAnimMap = spriteAnimations[animName];

		for (auto& anim : animMap)
		{
			Animation* newAnim = new Animation();

			newAnim->copyFrom(anim.second);
			crtAnimMap[spriteMap[anim.first]] = newAnim;
		}
	}

	// copy weapons
	for (auto& wi : other->weapons)
	{
		Weapon* wiNew = new Weapon();

		wiNew->copyFrom(wi.second);
		// parent to this
		wiNew->parentUnit = this;
		// attach to new sprite
		wiNew->attachTo = spriteMap[wi.second->attachTo];
		weapons[wi.first] = wiNew;
		if (unitResource->unitType == UnitType::Player)
			wiNew->fireSound.channel = SoundChannel::Player;
		if (unitResource->unitType == UnitType::Enemy)
			wiNew->fireSound.channel = SoundChannel::Enemy;
		if (unitResource->unitType == UnitType::Item)
			wiNew->fireSound.channel = SoundChannel::Item;
	}

	// copy sounds
	for (auto& snd : other->sounds)
	{
		Sound* newSnd = new Sound();

		newSnd->channel = snd.first;
		newSnd->soundResource = snd.second->soundResource;
		sounds[snd.first] = newSnd;
	}

	setAnimation(currentAnimationName);

	// create the script class instance and init it
	scriptClass = other->unitResource->script ? other->unitResource->script->createClassInstance(this) : nullptr;

	// controller script instances
	for (auto& ctrl : unitResource->controllers)
	{
		auto ctrlClassInst = ctrl.second.script->createClassInstance<Unit>(this);
		CALL_LUA_FUNC2(ctrlClassInst, "setup", &ctrl.second.parameters);
		controllers[ctrl.first] = ctrlClassInst;
	}
}

void Unit::initializeFrom(UnitResource* res)
{
	reset();
	unitResource = res;
	name = res->name;
	speed = res->speed;
	visible = res->visible;
	collide = res->collide;
	shadow = res->shadow;

	// map from other unit to new sprites
	std::map<SpriteInstanceResource*, Sprite*> spriteMap;

	// create the sprites for this unit
	for (auto& iter : res->sprites)
	{
		Sprite* spr = new Sprite();

		spr->initializeFrom(iter.second);
		spr->unit = this;
		sprites.push_back(spr);
		spriteMap[iter.second] = spr;
	}

	std::sort(sprites.begin(), sprites.end(), [](const Sprite* a, const Sprite* b) { return a->orderIndex < b->orderIndex; });

	if (res->rootName.size())
	{
		auto rootIter = res->sprites.find(res->rootName);

		if (rootIter != res->sprites.end() && rootIter->second)
		{
			auto spriteIter = spriteMap.find(rootIter->second);
			root = spriteIter != spriteMap.end() ? spriteIter->second : nullptr;
		}
		else
		{
			LOG_WARN("Root sprite '{}' not found in unit '{}'", res->rootName, name);
		}
	}

	// if no root specified, use first sprite as root
	if (!root && sprites.size())
	{
		root = sprites[0];
	}

	for (auto& iter : res->sprites)
	{
		SpriteInstanceResource* sprRes = iter.second;

		if (!sprRes)
			continue;

		Sprite* spr = spriteMap[sprRes];

		if (spr == root)
		{
			spr->parent = nullptr;
			continue;
		}

		Sprite* parent = nullptr;

		if (!sprRes->parentName.empty())
		{
			auto parentIter = res->sprites.find(sprRes->parentName);

			if (parentIter != res->sprites.end() && parentIter->second && spriteMap.find(parentIter->second) != spriteMap.end())
			{
				parent = spriteMap[parentIter->second];
			}
			else
			{
				LOG_WARN("Sprite '{}' parent '{}' not found in unit '{}'", spr->name, sprRes->parentName, name);
				parent = root;
				spr->parentName.clear();
			}
		}
		else if (sprRes->relativeToRoot)
		{
			parent = root;
		}

		if (parent == spr)
		{
			LOG_WARN("Sprite '{}' cannot be parent of itself in unit '{}'", spr->name, name);
			parent = root;
			spr->parentName.clear();
		}

		spr->parent = parent;
	}

	if (root)
		root->parent = nullptr;

	buildSpriteHierarchy();

	// copy sprite animations
	for (auto& spriteIter : res->sprites)
	{
		auto& sprName = spriteIter.first;
		auto& sprRes = spriteIter.second;

		if (sprRes)
		{
			for (auto& anim : sprRes->animations)
			{
				Animation* newAnim = new Animation();

				newAnim->initializeFrom(anim.second);
				newAnim->unit = this;
				spriteAnimations[anim.first][spriteMap[sprRes]] = newAnim;
			}
		}
	}

	// create weapons
	for (auto& weaponRes : res->weapons)
	{
		if (!weaponRes.second || !weaponRes.second->weaponResource)
		{
			LOG_ERROR("Unit '{}': weapon '{}' has no resource", name, weaponRes.first);
			continue;
		}

		auto spriteIter = spriteMap.find(weaponRes.second->attachTo);

		if (spriteIter == spriteMap.end() || !spriteIter->second)
		{
			LOG_ERROR("Unit '{}': weapon '{}' has no attached sprite", name, weaponRes.first);
			continue;
		}

		Weapon* weapon = new Weapon();

		weapon->initializeFrom(weaponRes.second->weaponResource);
		weapon->parentUnit = this;
		weapon->groupIndex = weaponRes.second->groupIndex;
		weapon->attachTo = spriteIter->second;
		weapon->active = weaponRes.second->active;
		weapon->params.ammo = weaponRes.second->ammo;
		weapon->autoFire = weaponRes.second->autoFire;
		weapon->params.position = weaponRes.second->localPosition;
		if (unitResource->unitType == UnitType::Player)
			weapon->fireSound.channel = SoundChannel::Player;
		if (unitResource->unitType == UnitType::Enemy)
			weapon->fireSound.channel = SoundChannel::Enemy;
		if (unitResource->unitType == UnitType::Item)
			weapon->fireSound.channel = SoundChannel::Item;
		weapons[weaponRes.first] = weapon;
	}

	for (auto& snd : res->sounds)
	{
		// search if the channel was created
		// we only create a sound object for each channel
		// then we can play sound on specific channels
		auto iter = sounds.find(snd.second.channel);

		if (iter == sounds.end())
		{
			Sound* newSnd = new Sound();
			newSnd->channel = snd.second.channel;
			sounds[snd.second.channel] = newSnd;
		}
	}

	scriptClass = res->script ? res->script->createClassInstance(this) : nullptr;

	// controller script instances
	// has to be last since they will try to references sprites, weapons, etc.
	for (auto& ctrl : res->controllers)
	{
		auto ctrlClassInst = ctrl.second.script->createClassInstance<Unit>(this);
		CALL_LUA_FUNC2(ctrlClassInst, "setup", &ctrl.second.parameters);
		controllers[ctrl.first] = ctrlClassInst;
	}
}

void Unit::buildSpriteHierarchy()
{
	renderSprites.clear();

	for (auto& spr : sprites)
	{
		spr->children.clear();
	}

	if (root)
	{
		root->children.clear();
		root->parent = nullptr;
	}

	for (auto& spr : sprites)
	{
		if (spr == root)
		{
			spr->parent = nullptr;
			continue;
		}

		if (spr->parent)
		{
			spr->parent->children.push_back(spr);
		}
	}

	auto orderSort = [](const Sprite* a, const Sprite* b) { return a->orderIndex < b->orderIndex; };
	std::vector<Sprite*> topLevel;

	for (auto& spr : sprites)
	{
		if (!spr->parent)
			topLevel.push_back(spr);
	}

	bool rootInSprites = std::find(sprites.begin(), sprites.end(), root) != sprites.end();

	if (root && !rootInSprites)
	{
		topLevel.push_back(root);
	}

	std::sort(topLevel.begin(), topLevel.end(), orderSort);

	for (auto& rootSpr : topLevel)
	{
		std::vector<Sprite*> stack;

		stack.push_back(rootSpr);

		while (!stack.empty())
		{
			Sprite* spr = stack.back();

			stack.pop_back();
			renderSprites.push_back(spr);
			std::sort(spr->children.begin(), spr->children.end(), orderSort);

			for (auto iter = spr->children.rbegin(); iter != spr->children.rend(); ++iter)
			{
				stack.push_back(*iter);
			}
		}
	}
}

void Unit::updateTransforms()
{
	refreshSpriteParents();

	bool rootInSprites = std::find(sprites.begin(), sprites.end(), root) != sprites.end();

	for (auto& spr : sprites)
	{
		if (!spr->parent)
			updateSpriteTransforms(spr);
	}

	if (root && !rootInSprites)
	{
		updateSpriteTransforms(root);
	}
}

void Unit::refreshSpriteParents()
{
	bool hierarchyChanged = false;

	for (auto& spr : sprites)
	{
		if (spr == root || !spr->parentName.empty())
			continue;

		Sprite* parent = spr->relativeToRoot ? root : nullptr;

		if (spr->parent != parent)
		{
			spr->parent = parent;
			hierarchyChanged = true;
		}
	}

	if (hierarchyChanged)
		buildSpriteHierarchy();
}

void Unit::updateSpriteTransforms(Sprite* sprite)
{
	Mat2x3 parentWorld = sprite->parent ? sprite->parent->worldMatrix : Mat2x3::identity();

	sprite->unit = this;
	sprite->updateWorldTransform(parentWorld);
	sprite->computeScreenRects();

	for (auto& child : sprite->children)
	{
		updateSpriteTransforms(child);
	}
}

void Unit::load(TilemapObject& object)
{
	name = object.name;

	auto animIter = object.properties.find("animationName");

	if (animIter != object.properties.end())
		currentAnimationName = animIter->second;

	visible = object.visible;

	auto shadowIter = object.properties.find("shadow");
	shadow = shadowIter != object.properties.end() && shadowIter->second == "true";

	auto speedIter = object.properties.find("speed");

	if (speedIter != object.properties.end() && !speedIter->second.empty())
	{
		speed = atof(speedIter->second.c_str());
	}

	if (!root) root = new Sprite();
	if (root) root->position = object.position;
	buildSpriteHierarchy();
	stageIndex = 0;
}

void Unit::update(Game* game)
{
	if (!visible)
		return;

	f32 deltaTime = isPlayer() ? game->realDeltaTime : game->deltaTime;

	deleteQueuedSprites();
	computeHealth();

	if (unitResource && appeared)
	{
		int index = 0;
		for (auto& stage : unitResource->stages)
		{
			if (health <= stage->triggerOnHealth && stage != currentStage)
			{
				//TODO: maybe just use a currentStageIndex
				auto iter = std::find(triggeredStages.begin(), triggeredStages.end(), stage);

				if (iter != triggeredStages.end()) continue;

				triggeredStages.push_back(stage);
				CALL_LUA_FUNC("onStageChange", currentStage ? currentStage->name : "", stage->name);
				currentStage = stage;
				stageIndex = index;
				break;
			}

			++index;
		}
	}

	if (spriteAnimationMap)
	{
		for (auto& iter : *spriteAnimationMap)
		{
			auto& spr = iter.first;
			auto& sprAnim = iter.second;

			if (sprAnim->active)
			{
				sprAnim->update(deltaTime);
				sprAnim->animateSprite(spr);
			}
		}
	}

	for (auto& ctrl : controllers)
	{
		CALL_LUA_FUNC2(ctrl.second, "onUpdate");
	}

	for (auto& spr : sprites)
	{
		spr->update(game);
	}

	updateTransforms();

	for (auto& wp : weapons)
	{
		wp.second->update(game);
	}

	computeBoundingBox();

	if (appeared && unitResource)
	{
		if (unitResource->autoDeleteType == AutoDeleteType::EndOfScreen)
		{
			if (game->screenMode == ScreenMode::Vertical)
			{
				if (boundingBox.y > game->graphics->videoHeight)
					deleteMeNow = true;
			}
			else if (game->screenMode == ScreenMode::Horizontal)
			{
				if (boundingBox.right() < 0)
					deleteMeNow = true;
			}
		}
		else if (unitResource->autoDeleteType == AutoDeleteType::OutOfScreen)
		{
			if (boundingBox.x > game->graphics->videoWidth
				|| boundingBox.y > game->graphics->videoHeight
				|| boundingBox.right() < 0
				|| boundingBox.bottom() < 0)
			{
				deleteMeNow = true;
			}
		}
		else if (unitResource->autoDeleteType == AutoDeleteType::OffscreenBoundary)
		{
			if (!game->cameraState.offscreenBoundary.contains(boundingBox))
			{
				deleteMeNow = true;
			}
		}

		age += deltaTime;
	}

	deleteQueuedSprites();

	//TODO: call as fixed step/fps ?
	// maybe also have a onFixedUpdate like in Unity
	CALL_LUA_FUNC("onUpdate");
}

void Unit::computeHealth()
{
	health = 0;
	maxHealth = 0.0f;

	for (auto& spr : sprites)
	{
		if (!spr->visible) continue;

		health += spr->health;
		maxHealth += spr->maxHealth;
	}

	if (maxHealth <= 0.0f)
	{
		health = 0;
		maxHealth = 0;
		return;
	}

	health = health / maxHealth * 100;
}

void Unit::setAnimation(const std::string& animName)
{
	if (spriteAnimations.find(animName) != spriteAnimations.end())
	{
		currentAnimationName = animName;
		spriteAnimationMap = &spriteAnimations[currentAnimationName];

		for (auto& animIter : *spriteAnimationMap)
		{
			animIter.second->rewind();
		}
	}
	else
	{
		currentAnimationName = "";
		spriteAnimationMap = nullptr;
	}
}

void Unit::computeBoundingBox()
{
	boundingBox.set(0, 0, 0, 0);

	if (root)
	{
		if (root->spriteResource)
		{
			boundingBox = root->rect;
		}
		else
		{
			boundingBox.setPosition(root->position);
			boundingBox.setSize(root->scale);
			boundingBox = Game::instance->worldToScreen(boundingBox, layerIndex);
		}

		for (auto& spr : sprites)
		{
			if (!spr->visible || spr == root)
				continue;

			boundingBox.add(spr->rect);
		}
	}
	else
	{
		boundingBox = Game::instance->worldToScreen(boundingBox, layerIndex);
	}

	boundingBox.x = roundf(boundingBox.x);
	boundingBox.y = roundf(boundingBox.y);
	boundingBox.width = roundf(boundingBox.width);
	boundingBox.height = roundf(boundingBox.height);

	if (!appeared)
	{
		if ((Game::instance->screenMode == ScreenMode::Vertical && boundingBox.bottom() > 0)
			|| (Game::instance->screenMode == ScreenMode::Horizontal && boundingBox.x < Game::instance->graphics->videoWidth))
		{
			appeared = true;
			CALL_LUA_FUNC("onAppeared");
		}
	}
}

void Unit::render(Graphics* gfx)
{
	if (!visible || !root)
		return;

	CALL_LUA_FUNC("onBeforeRender");

	// draw shadows first
	if (shadow && gfx->shadowToggle)
	for (auto& spr : renderSprites)
	{
		spr->renderShadow(gfx);
	}

	// draw color sprites
	for (auto& spr : renderSprites)
	{
		spr->render(gfx);
	}

	for (auto& weapon : weapons)
	{
		weapon.second->render(gfx);
	}

	for (auto& spr : renderSprites)
	{
		if (spr->selected)
		{
			spr->renderBox(gfx);
		}
	}

	if (selected)
	{
		gfx->color = Color(0, 1, 0, 1).getRgba();
		gfx->colorMode = (u32)ColorMode::Set;
		gfx->drawRect(root->rect, 3);
	}

	CALL_LUA_FUNC("onAfterRender");
}

Sprite* Unit::findSprite(const std::string& sname)
{
	for (auto& spr : sprites)
	{
		if (sname == spr->name)
			return spr;
	}

	return nullptr;
}

bool Unit::checkPixelCollision(struct Unit* other, std::vector<SpriteCollision>& collisions)
{
	bool collided = false;
	Vec2 collisionCenter;

	for (auto& sprInst1 : sprites)
	{
		for (auto& sprInst2 : other->sprites)
		{
			if (sprInst1->health > 0 && sprInst2->health > 0 && sprInst1->checkPixelCollision(sprInst2, collisionCenter))
			{
				collisions.push_back({sprInst1, sprInst2, collisionCenter});
				collided = true;
			}
		}
	}

	return collided;
}

void Unit::deleteSprite(struct Sprite* spr)
{
	if (!spr)
		return;

	if (spr == root)
	{
		LOG_DEBUG("Cannot delete root sprite of unit {}", name);
		return;
	}

	auto iter = std::find(sprites.begin(), sprites.end(), spr);

	if (iter == sprites.end())
		return;

	std::vector<Sprite*> children = spr->children;

	for (auto& child : children)
	{
		deleteSprite(child);
	}

	if (spr->parent)
	{
		auto& siblings = spr->parent->children;
		auto childIter = std::find(siblings.begin(), siblings.end(), spr);

		if (childIter != siblings.end())
			siblings.erase(childIter);
	}

	removeSpriteAnimations(spr);
	sprites.erase(iter);

	auto renderIter = std::find(renderSprites.begin(), renderSprites.end(), spr);

	if (renderIter != renderSprites.end())
		renderSprites.erase(renderIter);

	delete spr;
	buildSpriteHierarchy();
}

void Unit::deleteSprite(const std::string& sname)
{
	auto spr = findSprite(sname);

	if (spr)
	{
		deleteSprite(spr);
	}
}

void Unit::queueDeleteSprite(Sprite* what)
{
	deleteSpritesQueue.insert(what);
}

void Unit::deleteQueuedSprites()
{
	auto queue = deleteSpritesQueue;

	deleteSpritesQueue.clear();

	for (auto& spr : queue)
	{
		if (std::find(sprites.begin(), sprites.end(), spr) != sprites.end())
			deleteSprite(spr);
	}
}

void Unit::replaceSprite(const std::string& what, const std::string& with)
{
	auto sprWith = findSprite(with);
	auto sprWhat = findSprite(what);

	queueDeleteSprite(sprWhat);
	if (sprWith) sprWith->visible = true;
}

void Unit::removeSpriteAnimations(struct Sprite* spr)
{
	for (auto& sprAnimMapPair : spriteAnimations)
	{
		for (auto& sprAnimPair : sprAnimMapPair.second)
		{
			if (sprAnimPair.first == spr)
			{
				delete sprAnimPair.second;
				sprAnimMapPair.second.erase(spr);
				break;
			}
		}
	}
}

void Unit::hideAllSprites()
{
	for (auto& spr : sprites)
	{
		spr->visible = false;
	}
}

void Unit::disableAllWeapons()
{
	for (auto& wpn : weapons)
	{
		wpn.second->active = false;
	}
}

void Unit::playSound(const std::string& sndName)
{
	// find in resource
	auto iter = unitResource->sounds.find(sndName);

	if (iter == unitResource->sounds.end())
	{
		LOG_WARN("Cannot find sound to play: {}", sndName);
		return;
	}

	sounds[iter->second.channel]->soundResource = iter->second.soundResource;
	sounds[iter->second.channel]->play();
	LOG_INFO("Playing {} on {}", sounds[iter->second.channel]->soundResource->path, (u32)iter->second.channel);
}

bool Unit::isSoundPlaying(const std::string& name)
{
	auto iter = unitResource->sounds.find(name);

	if (iter == unitResource->sounds.end())
		return false;

	return sounds[iter->second.channel]->isPlaying();
}

bool Unit::isPlayer() const
{
	if (!unitResource) return false;
	return unitResource->unitType == UnitType::Player
		|| unitResource->unitType == UnitType::PlayerProjectile;
}

}
