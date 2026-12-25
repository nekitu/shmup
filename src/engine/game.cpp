#include "game.h"
#include <cfloat>
#include "graphics.h"
#define GLEW_STATIC
#include <GL/glew.h>
#include <iostream>
#include "color.h"
#include "texture_array.h"
#include "utils.h"
#include "resource_loader.h"
#include "image_atlas.h"
#include <SDL_mixer.h>
#include "animation.h"
#include "resources/sound_resource.h"
#include "resources/music_resource.h"
#include "resources/unit_resource.h"
#include "resources/sprite_resource.h"
#include "resources/weapon_resource.h"
#include "resources/tilemap_resource.h"
#include "resources/tileset_resource.h"
#include "resources/script_resource.h"
#include "resources/font_resource.h"
#include "unit.h"
#include "sprite.h"
#include "music.h"
#include "sound.h"
#include "weapon.h"
#include "projectile.h"
#include "tilemap_layer.h"
#include <filesystem>
#include <algorithm>
#define STB_IMAGE_IMPLEMENTATION
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
#include "stb_image.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
#include "particle_system.h"
#include "editor/editor.h"

namespace engine
{
Game* Game::instance = nullptr;

CollisionMatrix::CollisionMatrix()
{
	memset(matrix, 0, sizeof(u32) * (int)UnitType::Count * (int)UnitType::Count);
	set(UnitType::Enemy, UnitType::Player, CollideFlags::Collide);
	set(UnitType::Enemy, UnitType::PlayerProjectile, CollideFlags::Collide);
	set(UnitType::Player, UnitType::Item, CollideFlags::Collide |CollideFlags::Friends);
	set(UnitType::Player, UnitType::EnemyProjectile, CollideFlags::Collide);
}

void CollisionMatrix::set(UnitType a, UnitType b, u32 flags)
{
	matrix[(int)a][(int)b] = (CollideFlags)flags;
	matrix[(int)b][(int)a] = (CollideFlags)flags;
}

u32 CollisionMatrix::get(UnitType a, UnitType b)
{
	return matrix[(int)a][(int)b];
}

Game::Game()
{
	instance = this;
}

Game::~Game()
{
	shutdown();
}

std::string Game::makeFullDataPath(const std::string relativeDataPath)
{
	return instance->dataRoot + relativeDataPath;
}

void Game::loadConfig()
{
	Json::Value json;

	if (!loadJson(makeFullDataPath(configPath), json))
	{
		LOG_WARN("Using default config; failed to load '{}'", configPath);
		return;
	}

	windowWidth = json.get("windowWidth", windowWidth).asUInt();
	windowHeight = json.get("windowHeight", windowHeight).asUInt();
	videoWidth = json.get("videoWidth", videoWidth).asUInt();
	videoHeight = json.get("videoHeight", videoHeight).asUInt();
	windowTitle = json.get("windowTitle", windowTitle).asString();
	fullscreen = json.get("fullscreen", fullscreen).asBool();
	vSync = json.get("vSync", vSync).asBool();
	prebakedAtlas = json.get("prebakedAtlas", prebakedAtlas).asBool();
	pauseOnAppDeactivate = json.get("pauseOnAppDeactivate", pauseOnAppDeactivate).asBool();
	muteSounds = json.get("muteSounds", muteSounds).asBool();
	muteMusic = json.get("muteMusic", muteMusic).asBool();
	startupScreenScript = json.get("startupScreenScript", startupScreenScript).asString();
	cameraState.speed = json.get("cameraSpeed", cameraState.speed).asFloat();

	if (windowWidth == 0) windowWidth = 800;
	if (windowHeight == 0) windowHeight = 600;
	if (videoWidth == 0) videoWidth = 240;
	if (videoHeight == 0) videoHeight = 320;

	auto parallaxPixelSize = json.get("cameraParallaxPixelSize", cameraState.parallaxScale * videoWidth / 2.0f).asInt();

	// compute the parallax scale from pixels size 
	cameraState.parallaxScale = (f32)parallaxPixelSize / ((f32)videoWidth / 2.0f);

	auto screensJson = json.get("screens", Json::ValueType::arrayValue);

	for (u32 i = 0; i < screensJson.size(); i++)
	{
		Json::Value& screenInfoJson = screensJson[i];
		auto path = screenInfoJson.get("path", "").asString();

		if (path.empty())
		{
			LOG_WARN("Skipping screen entry {} with empty path", i);
			continue;
		}

		GameScreen* gs = new GameScreen();

		gs->id = i + 1;
		auto pos = path.find_last_of("/");

		if (pos != std::string::npos)
			gs->name = path.substr(pos + 1);
		else
			gs->name = path;

		gs->path = path;
		gs->active = screenInfoJson.get("active", false).asBool();
		gameScreens.push_back(gs);

		LOG_INFO("Adding game screen: {} path: {}", gs->name, path);
	}

	if (!gameScreens.empty() && !startupScreenScript.empty())
	{
		bool anyActive = false;

		for (auto& gs : gameScreens)
			anyActive = anyActive || gs->active;

		if (!anyActive)
		{
			for (auto& gs : gameScreens)
			{
				if (gs->path == startupScreenScript)
				{
					gs->active = true;
					break;
				}
			}
		}
	}

	auto mapsJson = json.get("tilemaps", Json::ValueType::arrayValue);

	for (u32 i = 0; i < mapsJson.size(); i++)
	{
		Json::Value& mapInfoJson = mapsJson[i];
		auto title = mapInfoJson.get("title", "").asString();
		auto mapPath = mapInfoJson.get("path", "").asString();

		if (mapPath.empty())
		{
			LOG_WARN("Skipping map entry {} with empty path", i);
			continue;
		}

		LOG_INFO("Map: {} in {}", title, mapPath);
		maps.push_back(std::make_pair(title, mapPath));
	}
}

bool Game::initialize()
{
#if defined(_DEBUG) || defined(_RELDEBUG)
	spdlog::set_level(spdlog::level::debug); // Set global log level to debug
	LOG_DEBUG("Debug mode enabled");
#endif

	// change log pattern
	spdlog::set_pattern("[%^%L%$] %v");

	SDL_SetMainReady();

	int err = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC | SDL_INIT_GAMECONTROLLER);

	if (err != 0)
	{
		LOG_ERROR("SDL initialize error: {}", SDL_GetError());
		return false;
	}

	// audio is optional, a machine without a sound device can still run the game
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
	{
		LOG_WARN("SDL audio initialize error: {}", SDL_GetError());
	}

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	window = SDL_CreateWindow(
		windowTitle.c_str(),
		SDL_WINDOWPOS_CENTERED,
		SDL_WINDOWPOS_CENTERED,
		windowWidth, windowHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0));

	if (!window)
	{
		LOG_ERROR("Cannot create window: {}", SDL_GetError());
		return false;
	}

	if (fullscreen)
	{
		int w, h;
		SDL_GetWindowSize(window, &w, &h);
		windowWidth = w;
		windowHeight = h;
	}

	LOG_INFO("Creating GL context...");
	glContext = SDL_GL_CreateContext(window);

	if (!glContext)
	{
		LOG_ERROR("Cannot create GL context for SDL: {}", SDL_GetError());
		return false;
	}

	if (SDL_GL_MakeCurrent(window, glContext) != 0)
	{
		LOG_ERROR("Cannot make GL context current: {}", SDL_GetError());
		return false;
	}

	SDL_GL_SetSwapInterval(vSync ? 1 : 0);
	SDL_ShowWindow(window);
	SDL_RaiseWindow(window);

	GLenum errGlew = 0;
	glewExperimental = GL_TRUE;
	LOG_INFO("Initializing GLEW...");

	errGlew = glewInit();

	if (errGlew != GLEW_OK)
	{
		LOG_ERROR("Cannot initialize GLEW. Error: {}", reinterpret_cast<const char*>(glewGetErrorString(errGlew)));
		return false;
	}

	LOG_INFO("Initializing audio mixer...");

	int result = 0;
	int flags = MIX_INIT_OGG | MIX_INIT_MP3;

	if (flags != (result = Mix_Init(flags))) {
		LOG_WARN("Could not initialize mixer (result: {} flags {})", result, flags);
		LOG_WARN("Mix_Init: {}", Mix_GetError());
	}
	else
	{
		LOG_INFO("SDL Mixer initialization done");
	}

	initializeAudio();
	graphics = new Graphics(this);

	if (!graphics->initialized)
	{
		LOG_ERROR("Graphics initialization failed");
		return false;
	}

	resourceLoader = new ResourceLoader();
	resourceLoader->atlas = graphics->atlas;
	editor = new editor::Editor(this);

	cameraState.offscreenBoundary = Rect(0, 0, graphics->videoWidth, graphics->videoHeight);
	cameraState.offscreenBoundary = cameraState.offscreenBoundary.getCenterScaled(cameraState.offscreenBoundaryScale);

	if (!initializeLua())
	{
		LOG_ERROR("Lua initialization failed");
		return false;
	}

	input.initialize();
	input.loadActions("input_actions");
	input.loadMappings("input_mappings");

	music = new Music();
	projectilePool.resize(maxProjectileCount);
	freeProjectiles.reserve(maxProjectileCount);

	for (auto& proj : projectilePool)
		freeProjectiles.push_back(&proj);

	preloadSprites();
	preloadTilesetAndTilemapImages();

	if (!prebakedAtlas)
	{
		LOG_INFO("Packing atlas sprites...");

		if (!graphics->atlas->pack())
			LOG_ERROR("Atlas packing reported errors");

		LOG_INFO("Computing sprite params after packing...");

		for (auto& spriteResource : resourceLoader->sprites)
		{
			spriteResource->computeParamsAfterAtlasGeneration();
		}
	}

	lastTime = SDL_GetTicks64();

	LOG_INFO("Initializing active game screens...");

	for (auto& gs : gameScreens)
	{
		gs->script = resourceLoader->loadScript(gs->path);

		if (!gs->script)
		{
			LOG_ERROR("Cannot load screen script '{}'", gs->path);
			continue;
		}

		gs->scriptClass = gs->script->createClassInstance(gs);

		if (gs->active && gs->scriptClass)
		{
			LOG_INFO("Activate game screen: {}", gs->name);
			CALL_LUA_FUNC2(gs->scriptClass, "onActivate");
		}
	}

	lastTime = SDL_GetTicks64();

	LOG_INFO("Game initialization done");

	return true;
}

void Game::shutdown()
{
	if (shutdownDone)
		return;

	shutdownDone = true;

	if (editor)
	{
		editor->shutdown();
		delete editor;
		editor = nullptr;
	}

	if (music)
	{
		delete music;
		music = nullptr;
	}

	for (auto& gs : gameScreens)
	{
		if (gs->scriptClass)
			CALL_LUA_FUNC2(gs->scriptClass, "onDeactivate");

		delete gs->scriptClass;
		gs->scriptClass = nullptr;
		delete gs;
	}

	gameScreens.clear();

	for (auto& unit : units)
		delete unit;

	units.clear();

	for (auto& unit : newUnits)
		delete unit;

	newUnits.clear();
	projectiles.clear();
	projectilePool.clear();
	freeProjectiles.clear();

	if (resourceLoader)
	{
		for (auto& res : resourceLoader->resources)
		{
			if (!res.second)
				continue;

			if (res.second->type == ResourceType::Script)
			{
				delete res.second;
			}
			else
			{
				res.second->unload();
				delete res.second;
			}
		}

		resourceLoader->resources.clear();
		resourceLoader->sprites.clear();
		resourceLoader->scripts.clear();
		delete resourceLoader;
		resourceLoader = nullptr;
	}

	shutdownLua();

	if (graphics)
	{
		delete graphics;
		graphics = nullptr;
	}

	input.shutdown();

	if (glContext)
	{
		SDL_GL_DeleteContext(glContext);
		glContext = nullptr;
	}

	if (window)
	{
		SDL_DestroyWindow(window);
		window = nullptr;
	}

	Mix_CloseAudio();
	Mix_Quit();
	SDL_Quit();
}

void Game::createPlayers()
{
	for (u32 i = 0; i < maxPlayerCount; i++)
	{
		if (playerState[i].unit)
		{
			Unit* oldUnit = playerState[i].unit;

			units.erase(std::remove(units.begin(), units.end(), oldUnit), units.end());
			newUnits.erase(std::remove(newUnits.begin(), newUnits.end(), oldUnit), newUnits.end());
			CALL_LUA_FUNC2(oldUnit->scriptClass, "onDelete");
			delete oldUnit;
			playerState[i].unit = nullptr;
		}

		auto unitRes = resourceLoader->loadUnit("units/player");

		if (!unitRes)
		{
			LOG_ERROR("Cannot load player unit resource");
			continue;
		}

		auto unit = new Unit();
		unit->initializeFrom(unitRes);

		if (!unit->root)
		{
			LOG_ERROR("Player unit has no root sprite");
			delete unit;
			continue;
		}

		unit->name = "Player" + std::to_string(i + 1);
		unit->root->position.x = graphics->videoWidth / 2;
		unit->root->position.y = graphics->videoHeight / 2;
		unit->layerIndex = (u32)~0 - 1;
		playerState[i].unit = unit;
		newUnits.push_back(unit);
	}
}

bool Game::initializeAudio()
{
	// initialize SDL_mixer
	if (Mix_OpenAudio(22050, MIX_DEFAULT_FORMAT, 2, 4096) == -1)
	{
		LOG_WARN("Audio device unavailable: {}", Mix_GetError());
		return false;
	}

	Mix_Volume(-1, muteSounds ? 0 : MIX_MAX_VOLUME);
	Mix_VolumeMusic(muteMusic ? 0 : MIX_MAX_VOLUME);

	return true;
}

void Game::updateCamera()
{
	if (cameraState.animatingSpeed)
	{
		cameraState.speedAnimateTime += deltaTime * cameraState.speedAnimateSpeed;

		if (cameraState.speedAnimateTime >= 1.0f)
		{
			cameraState.animatingSpeed = false;
			cameraState.speed = cameraState.newSpeed;
		}
		else
		{
			cameraState.speed = lerp(cameraState.oldSpeed, cameraState.newSpeed, cameraState.speedAnimateTime);
		}
	}

	if (screenMode == ScreenMode::Vertical)
	{
		cameraState.position.y += cameraState.speed * deltaTime;
		cameraState.position.x = cameraState.parallaxOffset;
	}
	else
	{
		cameraState.position.x += cameraState.speed * deltaTime;
		cameraState.position.y = cameraState.parallaxOffset;
	}
}

void Game::mainLoop()
{
	while (!exitGame)
	{
		computeDeltaTime();
		updateTimeScaleAnimation();
		input.update();
		music->update();

		if (input.wasPressed("toggleEditor") && editor)
		{
			editor->toggle();
		}

#ifdef ENGINE_DEVMODE
		if (input.isDown("exit"))
			exitGame = true;

		bool reloadScripts = input.wasPressed("reloadScripts");
		bool reloadSprites = input.wasPressed("reloadSprites");
		bool reloadAnimations = input.wasPressed("reloadAnimations");
		bool pause = input.wasPressed("pause");

		if (reloadScripts)
		{
			resourceLoader->reloadScripts();
		}

		if (reloadSprites)
		{
			resourceLoader->reloadSprites();
		}

		if (reloadAnimations)
		{
			resourceLoader->reloadAnimations();
		}

		if (pause)
		{
			pauseGame = !pauseGame;
		}
#endif
		if (pauseGame)
		{
			deltaTime = 0;
		}

		for (auto& scr : gameScreens)
		{
			if (scr->active)
			{
				CALL_LUA_FUNC2(scr->scriptClass, "onUpdate", deltaTime);
			}
		}

		updateScreenFx();
		updateCamera();
		updateTileAnimations();

		updatingUnits = true;

		for (auto& unit : units)
		{
			unit->update(this);
		}

		for (auto& proj : projectiles)
		{
			if (proj->used)
				proj->update(this);
		}

		updatingUnits = false;

		if (pendingMapChange)
		{
			pendingMapChange = false;
			i32 pendingIndex = pendingMapIndex;
			pendingMapIndex = -1;
			changeMapByIndex(pendingIndex);
		}

		// add the new created units
		if (newUnits.size())
		{
			units.insert(units.end(), newUnits.begin(), newUnits.end());
			newUnits.clear();
			std::stable_sort(units.begin(), units.end(), [](Unit* a, Unit* b) { return a->layerIndex < b->layerIndex; });
		}

		checkCollisions();

		auto iter = units.begin();

		while (iter != units.end())
		{
			if ((*iter)->deleteMeNow)
			{
				CALL_LUA_FUNC2((*iter)->scriptClass, "onDelete");
				delete *iter;
				iter = units.erase(iter);
				continue;
			}

			++iter;
		}

		auto iterProj = projectiles.begin();
		while (iterProj != projectiles.end())
		{
			if ((*iterProj)->used && (*iterProj)->deleteMeNow)
			{
				iterProj = releaseProjectile(*iterProj);
				continue;
			}

			++iterProj;
		}

		// update and render the game graphics render target
		graphics->setupRenderTargetRendering();
		graphics->beginFrame();

		for (auto& gs : gameScreens)
		{
			if (gs->active)
			{
				CALL_LUA_FUNC2(gs->scriptClass, "onRender");
			}
		}

		if (screenFx.doingFade)
		{
			graphics->pushColor(screenFx.currentFadeColor);
			graphics->pushColorMode(ColorMode::Mul);
			graphics->pushAlphaMode(AlphaMode::Blend);
			graphics->drawQuad({ 0, 0, graphics->videoWidth, graphics->videoHeight }, graphics->atlas->whiteImage->uvRect);
			graphics->popColor();
			graphics->popColorMode();
			graphics->popAlphaMode();
		}

		graphics->endFrame();

		if (editor && editor->isEnabled())
		{
			editor->render();
		}
		else
		{
			// display the render target contents in the main backbuffer
			graphics->blitRenderTarget();
			SDL_GL_SwapWindow(window);
		}
	}
}

void Game::renderUnits()
{
	for (auto& unit : units)
	{
		for (auto& gs : gameScreens)
		{
			if (gs->active)
			{
				CALL_LUA_FUNC2(gs->scriptClass, "onBeforeRenderUnit", unit);
			}
		}

		unit->render(graphics);

		for (auto& gs : gameScreens)
		{
			if (gs->active)
			{
				CALL_LUA_FUNC2(gs->scriptClass, "onAfterRenderUnit", unit);
			}
		}
	}

	for (auto& unit : projectiles)
	{
		if (unit && unit->used)
			unit->render(graphics);
	}

	for (auto& gs : gameScreens)
	{
		if (gs->active)
		{
			CALL_LUA_FUNC2(gs->scriptClass, "onAfterRenderProjectiles");
		}
	}
}

void Game::checkCollisions()
{
	static std::unordered_map<Unit*, Unit*> collisionPairs;

	collisionPairs.clear();

	// check normal units
	for (auto& unit1 : units)
	{
		if (!unit1->collide) continue;

		for (auto& unit2 : units)
		{
			if (unit1 == unit2)
				continue;

			if (!unit1->unitResource) continue;
			if (!unit2->unitResource) continue;

			if (unit1->unitResource->unitType == unit2->unitResource->unitType) continue;

			if (!unit2->collide) continue;

			auto colFlags = collisionMatrix.get(unit1->unitResource->unitType, unit2->unitResource->unitType);

			if (!(colFlags & CollideFlags::Collide))
				continue;

			if (unit1->boundingBox.overlaps(unit2->boundingBox))
			{
				auto iter1 = collisionPairs.find(unit1);
				auto iter2 = collisionPairs.find(unit2);
				bool exists1 = false;
				bool exists2 = false;

				if (iter1 != collisionPairs.end() && iter1->second == unit2)
				{
					exists1 = true;
				}

				if (iter2 != collisionPairs.end() && iter2->second == unit1)
				{
					exists2 = true;
				}

				if (!exists1 && !exists2)
				{
					collisionPairs[unit1] = unit2;
				}
			}
		}
	}

	// check projectiles vs normal units
	for (auto& unitProj : projectiles)
	{
		if (!unitProj->used) continue;

		for (auto& unit2 : units)
		{
			if (unitProj == unit2) continue;

			if (!unit2->collide) continue;
			if (!unitProj->unitResource) continue;
			if (!unit2->unitResource) continue;
			if (unitProj->unitResource->unitType == unit2->unitResource->unitType) continue;

			auto colFlags = collisionMatrix.get(unit2->unitResource->unitType, unitProj->unitResource->unitType);

			if (!(colFlags & CollideFlags::Collide))
				continue;

			if (unitProj->boundingBox.overlaps(unit2->boundingBox))
			{
				auto iter1 = collisionPairs.find(unitProj);
				auto iter2 = collisionPairs.find(unit2);
				bool exists1 = false;
				bool exists2 = false;

				if (iter1 != collisionPairs.end() && iter1->second == unit2)
				{
					exists1 = true;
				}

				if (iter2 != collisionPairs.end() && iter2->second == unitProj)
				{
					exists2 = true;
				}

				if (!exists1 && !exists2)
				{
					collisionPairs[unitProj] = unit2;
				}
			}
		}
	}

	std::vector<SpriteCollision> pixelCols;

	for (auto& cp : collisionPairs)
	{
		pixelCols.clear();

		if (!cp.first->unitResource) continue;
		if (!cp.second->unitResource) continue;

		bool applyDamage = true;

		if (collisionMatrix.get(cp.first->unitResource->unitType, cp.second->unitResource->unitType) & CollideFlags::Friends)
		{
			applyDamage = false;
		}

		if (cp.first->checkPixelCollision(cp.second, pixelCols))
		{
			// delete projectiles colliding with other normal units
			if (cp.first->unitResource->unitType == UnitType::EnemyProjectile
				|| cp.first->unitResource->unitType == UnitType::PlayerProjectile)
			{
				cp.first->deleteMeNow = true;
			}

			if (cp.second->unitResource->unitType == UnitType::EnemyProjectile
				|| cp.second->unitResource->unitType == UnitType::PlayerProjectile)
			{
				cp.second->deleteMeNow = true;
			}

			if (cp.first->scriptClass || cp.second->scriptClass)
			{
				LuaIntf::LuaRef colsTbl = LuaIntf::LuaRef::createTable(getLuaState());

				for (int i = 0; i < pixelCols.size(); i++)
				{
					LuaIntf::LuaRef col = LuaIntf::LuaRef::createTable(getLuaState());

					col.set("sprite1", pixelCols[i].sprite1);
					col.set("sprite2", pixelCols[i].sprite2);
					col.set("collisionCenter", pixelCols[i].collisionCenter);
					colsTbl.set(i + 1, col);

					// inflict damage if not friends
					if (applyDamage)
					{
						pixelCols[i].sprite1->hit(pixelCols[i].sprite2->damage);
						pixelCols[i].sprite2->hit(pixelCols[i].sprite1->damage);
					}
				}

				CALL_LUA_FUNC2(cp.first->scriptClass, "onCollide", cp.second, colsTbl)
				CALL_LUA_FUNC2(cp.second->scriptClass, "onCollide", cp.first, colsTbl)
			}
		}
	}
}

BeamCollisionInfo Game::checkBeamIntersection(Unit* unit, Sprite* sprite, const Vec2& pos, f32 beamWidth, f32 beamDir)
{
	BeamCollisionInfo closest;
	Rect rc;

	closest.beamStart = pos;
	closest.distance = FLT_MAX;

	if (screenMode == ScreenMode::Vertical)
	{
		rc.set(pos.x - beamWidth / 2, 0, beamWidth, pos.y);
	}
	else if (screenMode == ScreenMode::Horizontal)
	{
		rc.set(pos.x, pos.y - beamWidth / 2, graphics->videoWidth - pos.x, beamWidth);
	}

	UnitType beamUnitType = UnitType::None;

	if (unit->unitResource)
	{
		beamUnitType = unit->unitResource->unitType == UnitType::Player ? UnitType::PlayerProjectile : UnitType::EnemyProjectile;
	}

	for (auto& otherUnit : units)
	{
		if (otherUnit == unit || !otherUnit->collide) continue;
		if (!otherUnit->unitResource) continue;
		if (!unit->unitResource) continue;

		auto colFlags = collisionMatrix.get(beamUnitType, otherUnit->unitResource->unitType);

		if (!colFlags)
		{
			continue;
		}

		closest.friendly = CollideFlags::Friends & colFlags;

		for (auto& otherSprite : otherUnit->sprites)
		{
			if (sprite == otherSprite) continue;
			if (!otherSprite->collide) continue;
			if (otherSprite->health <= 0) continue;

			if (otherSprite->rect.overlaps(rc))
			{
				Rect partRc;

				partRc.x = fmaxf(rc.x, otherSprite->rect.x);
				partRc.y = fmaxf(rc.y, otherSprite->rect.y);
				partRc.width = fminf(rc.right(), otherSprite->rect.right()) - partRc.x;
				partRc.height = fminf(rc.bottom(), otherSprite->rect.bottom()) - partRc.y;

				if (partRc.width < 1.0f || partRc.height < 1.0f)
					continue;

				bool hit = false;
				Vec2 col;
				bool directHit = false;

				if (screenMode == ScreenMode::Vertical)
				{
					i32 x0 = (i32)ceilf(partRc.x);
					i32 x1 = (i32)floorf(partRc.right());
					i32 y0 = (i32)ceilf(partRc.y);
					i32 y1 = (i32)floorf(partRc.bottom());

					col.x = pos.x;

					for (i32 y = y1 - 1; y >= y0 && !hit; --y)
					{
						for (i32 x = x0; x < x1; ++x)
						{
							Vec2 screenPoint((f32)x + 0.5f, (f32)y + 0.5f);
							Vec2 worldPoint = screenToWorld(screenPoint, otherUnit->layerIndex);

							if (otherSprite->isOpaqueAtWorld(worldPoint))
							{
								Vec2 centerPoint(pos.x, screenPoint.y);
								Vec2 centerWorld = screenToWorld(centerPoint, otherUnit->layerIndex);

								hit = true;
								col.y = screenPoint.y;
								directHit = otherSprite->isOpaqueAtWorld(centerWorld);
								break;
							}
						}
					}

					if (hit)
					{
						f32 dist = pos.y - col.y;

						if (dist >= 0.0f && dist < closest.distance)
						{
							closest.directHit = directHit;
							closest.valid = true;
							closest.distance = dist;
							closest.point = col;
							closest.unit = otherUnit;
							closest.sprite = otherSprite;
						}
					}
				}
				else if (screenMode == ScreenMode::Horizontal)
				{
					i32 x0 = (i32)ceilf(partRc.x);
					i32 x1 = (i32)floorf(partRc.right());
					i32 y0 = (i32)ceilf(partRc.y);
					i32 y1 = (i32)floorf(partRc.bottom());

					col.y = pos.y;

					for (i32 x = x0; x < x1 && !hit; ++x)
					{
						for (i32 y = y0; y < y1; ++y)
						{
							Vec2 screenPoint((f32)x + 0.5f, (f32)y + 0.5f);
							Vec2 worldPoint = screenToWorld(screenPoint, otherUnit->layerIndex);

							if (otherSprite->isOpaqueAtWorld(worldPoint))
							{
								Vec2 centerPoint(screenPoint.x, pos.y);
								Vec2 centerWorld = screenToWorld(centerPoint, otherUnit->layerIndex);

								hit = true;
								col.x = screenPoint.x;
								directHit = otherSprite->isOpaqueAtWorld(centerWorld);
								break;
							}
						}
					}

					if (hit)
					{
						f32 dist = col.x - pos.x;

						if (dist >= 0.0f && dist < closest.distance)
						{
							closest.directHit = directHit;
							closest.valid = true;
							closest.distance = dist;
							closest.point = col;
							closest.unit = otherUnit;
							closest.sprite = otherSprite;
						}
					}
				}
			}
		}
	}

	return closest;
}

Vec2 Game::worldToScreen(const Vec2& pos, u32 layerIndex)
{
	Vec2 newPos = pos;

	newPos.x = roundf(newPos.x);
	newPos.y = roundf(newPos.y);

	if (!Game::instance->map || layerIndex >= Game::instance->map->layers.size())
	{
		return newPos;
	}

	if (!Game::instance->map->layers[layerIndex].cameraScroll
		&& !Game::instance->map->layers[layerIndex].cameraParallax)
	{
		return pos;
	}

	if (!Game::instance->map->layers[layerIndex].cameraScroll
		&& Game::instance->map->layers[layerIndex].cameraParallax)
	{
		newPos.x += cameraState.positionOffset.x * Game::instance->map->layers[layerIndex].cameraParallaxScale;
		newPos.y += cameraState.positionOffset.y * Game::instance->map->layers[layerIndex].cameraParallaxScale;

		return newPos;
	}

	newPos.x += cameraState.position.x + cameraState.positionOffset.x * Game::instance->map->layers[layerIndex].cameraParallaxScale;
	newPos.y += cameraState.position.y * Game::instance->map->layers[layerIndex].cameraParallaxScale + cameraState.positionOffset.y * Game::instance->map->layers[layerIndex].cameraParallaxScale;

	return newPos;
}

Vec2 Game::screenToWorld(const Vec2& pos, u32 layerIndex)
{
	Vec2 newPos = pos;

	if (!Game::instance->map || layerIndex >= Game::instance->map->layers.size())
	{
		return newPos;
	}

	if (!Game::instance->map->layers[layerIndex].cameraScroll
		&& !Game::instance->map->layers[layerIndex].cameraParallax)
	{
		return pos;
	}

	if (!Game::instance->map->layers[layerIndex].cameraScroll
		&& Game::instance->map->layers[layerIndex].cameraParallax)
	{
		newPos.x -= cameraState.positionOffset.x * Game::instance->map->layers[layerIndex].cameraParallaxScale;
		newPos.y -= cameraState.positionOffset.y * Game::instance->map->layers[layerIndex].cameraParallaxScale;

		return newPos;
	}

	newPos.x -= cameraState.position.x + cameraState.positionOffset.x * Game::instance->map->layers[layerIndex].cameraParallaxScale;
	newPos.y -= cameraState.position.y + cameraState.positionOffset.y * Game::instance->map->layers[layerIndex].cameraParallaxScale;

	return newPos;
}

Rect Game::worldToScreen(const Rect& rc, u32 layerIndex)
{
	Vec2 pos = worldToScreen({ rc.x, rc.y }, layerIndex);
	return { pos.x, pos.y, rc.width, rc.height };
}

Rect Game::screenToWorld(const Rect& rc, u32 layerIndex)
{
	Vec2 pos = screenToWorld({ rc.x, rc.y }, layerIndex);
	return { pos.x, pos.y, rc.width, rc.height };
}

void Game::preloadSprites()
{
	LOG_INFO("Preloading sprites...");

	auto recursiveSearch = [](const std::string& currentPath)
	{
		static void (*recursiveSearchIn)(const std::string&) = [](const std::string& currentPath)
		{
			for (auto& p : std::filesystem::directory_iterator(currentPath))
			{
				auto path = p.path();

				if (p.is_regular_file())
				{
					if (path.extension() == ".json")
					{
						path.replace_extension("");
						auto str = path.relative_path().u8string();
						std::replace(str.begin(), str.end(), '\\', '/');
						replaceAll(str, Game::instance->dataRoot, "");
					Game:instance->resourceLoader->loadSprite(str);
					}
				}
				else if (p.is_directory())
				{
					recursiveSearchIn(path.relative_path().u8string());
				}
			}
		};

		recursiveSearchIn(currentPath);
	};

	recursiveSearch(dataRoot + "sprites");

	LOG_INFO("Computing sprite params after packing...");

	for (auto& spriteResource : resourceLoader->sprites)
	{
		spriteResource->computeParamsAfterAtlasGeneration();
	}
}

void Game::preloadTilesetAndTilemapImages()
{
	auto recursiveSearch = [](const std::string& currentPath)
	{
		static void (*recursiveSearchIn)(const std::string&) = [](const std::string& currentPath)
		{
			for (auto& p : std::filesystem::directory_iterator(currentPath))
			{
				auto path = p.path();

				if (p.is_regular_file())
				{
					if (path.extension() == ".png" || path.extension() == ".tga")
					{
						auto str = path.relative_path().u8string();
						std::replace(str.begin(), str.end(), '\\', '/');
						replaceAll(str, Game::instance->dataRoot, "");

						int width = 0;
						int height = 0;
						int comp = 0;
						stbi_uc* data = nullptr;

						LOG_DEBUG("Preloading {}", str);

						if (!Game::instance->prebakedAtlas)
						{
							data = stbi_load(Game::instance->makeFullDataPath(str).c_str(), &width, &height, &comp, 4);

							if (!data)
							{
								LOG_ERROR("Cannot preload image '{}': {}", str, stbi_failure_reason());
								continue;
							}
						}

						Game::instance->graphics->atlas->addImage(str, (Rgba32*)data, width, height);

						if (data)
							stbi_image_free(data);
					}
				}
				else if (p.is_directory())
				{
					recursiveSearchIn(path.relative_path().u8string());
				}
			}
		};

		recursiveSearchIn(currentPath);
	};

	LOG_INFO("Preloading tileset images...");
	recursiveSearch(dataRoot + "tilesets");
	LOG_INFO("Preloading tilemap images...");
	recursiveSearch(dataRoot + "tilemaps");
}

void Game::computeDeltaTime()
{
	u64 ticks = SDL_GetTicks64();
	u64 elapsed = ticks >= lastTime ? ticks - lastTime : 0;
	lastTime = ticks;
	realDeltaTime = deltaTime = (f32)elapsed / 1000.0f;

	if (realDeltaTime > 0.1f)
		realDeltaTime = 0.1f;

	deltaTime = realDeltaTime * timeScale;
}

void Game::animateTimeScale(f32 targetTimeScale, f32 holdSeconds, f32 inSpeed, f32 outSpeed)
{
	timeScaleState.targetScale = targetTimeScale;
	timeScaleState.holdSeconds = holdSeconds;
	timeScaleState.inSpeed = inSpeed;
	timeScaleState.outSpeed = outSpeed;
	timeScaleState.timer = 0;
	timeScaleState.previousScale = timeScale;
	timeScaleState.stateType = TimeScaleState::StateType::AnimateIn;
}

void Game::animateCameraSpeed(f32 towardsSpeed, f32 animSpeed)
{
	cameraState.speedAnimateSpeed = animSpeed;
	cameraState.speedAnimateTime = 0;
	cameraState.animatingSpeed = true;
	cameraState.oldSpeed = cameraState.speed;
	cameraState.newSpeed = towardsSpeed;
}

void Game::shakeCamera(const Vec2& force, f32 duration, u32 count)
{
	if (count == 0 || duration <= 0.0f)
	{
		screenFx.doingShake = false;
		screenFx.shakeCounter = 0;
		cameraState.positionOffset.clear();
		return;
	}

	screenFx.doingShake = true;
	screenFx.shakeTimer = 0;
	screenFx.shakeForce = force;
	screenFx.shakeCount = screenFx.shakeCounter = count;
	screenFx.shakeDuration = duration;
}

void Game::fadeScreen(const Color& color1, const Color& color2, f32 duration, bool revertBackAfter, u32 layer)
{
	if (duration <= 0.0f)
		duration = 0.0001f;

	screenFx.doingFade = true;
	screenFx.fadeTimer = 0;
	screenFx.fadeLayer = layer;
	screenFx.fadeTimerDir = 1;
	screenFx.fadeColorFrom = color1;
	screenFx.fadeColorTo = color2;
	screenFx.fadeDuration = duration;
	screenFx.fadeRevertBackAfter = revertBackAfter;
}

void Game::updateScreenFx()
{
	if (screenFx.doingShake)
	{
		if (screenFx.shakeCount == 0 || screenFx.shakeDuration <= 0.0f)
		{
			screenFx.doingShake = false;
			cameraState.positionOffset.clear();
		}
		else
		{
			f32 slice = screenFx.shakeDuration / (f32)screenFx.shakeCount;
			screenFx.shakeTimer += deltaTime;

			if (screenFx.shakeTimer >= slice && !screenFx.shakeCounter)
			{
				screenFx.doingShake = false;
				cameraState.positionOffset.clear();
			}
			else if (screenFx.shakeTimer >= slice && screenFx.shakeCounter)
			{
				screenFx.shakeTimer = 0;
				f32 x = screenFx.shakeForce.x * (f32)screenFx.shakeCounter / (f32)screenFx.shakeCount;
				f32 y = screenFx.shakeForce.y * (f32)screenFx.shakeCounter / (f32)screenFx.shakeCount;
				cameraState.positionOffset.x = randomFloat(-x, x);
				cameraState.positionOffset.y = randomFloat(-y, y);
				screenFx.shakeCounter--;
			}
		}
	}

	if (screenFx.doingFade)
	{
		if (screenFx.fadeDuration <= 0.0f)
			screenFx.fadeDuration = 0.0001f;

		screenFx.fadeTimer += deltaTime * screenFx.fadeTimerDir * 1.0f / screenFx.fadeDuration;

		if (screenFx.fadeTimer >= 1 && screenFx.fadeTimerDir > 0)
		{
			if (screenFx.fadeRevertBackAfter)
			{
				screenFx.fadeTimer = 1;
				screenFx.fadeTimerDir = -1;
				screenFx.fadeRevertBackAfter = false;
			}
			else
			{
				screenFx.doingFade = false;
				screenFx.fadeTimer = 1;
				screenFx.currentFadeColor = screenFx.fadeColorFrom;
				graphics->alphaMode = (u32)AlphaMode::Mask;
			}
		}
		else if (screenFx.fadeTimerDir < 0 && screenFx.fadeTimer < 0)
		{
			screenFx.doingFade = false;
			graphics->alphaMode = (u32)AlphaMode::Mask;
		}
		else
		{
			screenFx.currentFadeColor = screenFx.fadeColorFrom + (screenFx.fadeColorTo - screenFx.fadeColorFrom) * screenFx.fadeTimer;
		}
	}
}

void Game::updateTileAnimations()
{
	for (auto& res : resourceLoader->resources)
	{
		if (res.second->type == ResourceType::Tileset)
		{
			TilesetResource* tset = (TilesetResource*)res.second;
			tset->updateAnimations(deltaTime);
		}
	}
}

void Game::updateTimeScaleAnimation()
{
	switch (timeScaleState.stateType)
	{
	case TimeScaleState::StateType::AnimateIn:
	{
		timeScaleState.timer += timeScaleState.inSpeed * realDeltaTime;

		if (timeScaleState.timer > 1.0f)
		{
			timeScaleState.timer = 0.0f;
			timeScaleState.stateType = TimeScaleState::StateType::Holding;
			timeScale = timeScaleState.targetScale;
		}
		else
		{
			timeScale = lerp(timeScaleState.previousScale, timeScaleState.targetScale, timeScaleState.timer);
		}
		break;
	}
	case TimeScaleState::StateType::Holding:
	{
		timeScaleState.timer += realDeltaTime;
		if (timeScaleState.timer >= timeScaleState.holdSeconds)
		{
			timeScaleState.timer = 0;
			timeScaleState.stateType = TimeScaleState::StateType::AnimateOut;
		}

		break;
	}
	case TimeScaleState::StateType::AnimateOut:
	{
		timeScaleState.timer += timeScaleState.outSpeed * realDeltaTime;

		if (timeScaleState.timer > 1.0f)
		{
			timeScaleState.timer = 0.0f;
			timeScaleState.stateType = TimeScaleState::StateType::Off;
			timeScale = timeScaleState.previousScale;
		}
		else
		{
			timeScale = lerp(timeScaleState.targetScale, timeScaleState.previousScale, timeScaleState.timer);
		}
		break;
	}
	default:
		break;
	}
}

void Game::showMousePointer(bool hide)
{
	SDL_ShowCursor(hide);
}

void Game::toggleFullscreen()
{
	if (!window)
		return;

	fullscreen = !fullscreen;
	SDL_SetWindowFullscreen(window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);

	int width, height;
	SDL_GetWindowSize(window, &width, &height);
	windowWidth = (u32)width;
	windowHeight = (u32)height;
}

void Game::deleteNonPersistentUnits()
{
	auto iter = units.begin();

	while (iter != units.end())
	{
		bool isPlayer = (*iter)->unitResource && (*iter)->unitResource->unitType == UnitType::Player;
		if (!isPlayer && !(*iter)->persistentOnChangeMap)
		{
			CALL_LUA_FUNC2((*iter)->scriptClass, "onDelete");
			delete *iter;
			iter = units.erase(iter);
		}
		else
		{
			++iter;
		}
	}
}

bool Game::changeMapByIndex(i32 index)
{
	if (index == -1)
		index = (i32)currentMapIndex + 1;

	if (index < 0 || (size_t)index >= maps.size())
	{
		LOG_ERROR("Map index out of range {}", index);
		return false;
	}

	if (updatingUnits)
	{
		pendingMapChange = true;
		pendingMapIndex = index;
		return true;
	}

	auto newMap = resourceLoader->loadTilemap(maps[(size_t)index].second);

	if (!newMap)
	{
		LOG_ERROR("Failed to load map '{}'", maps[(size_t)index].second);
		return false;
	}

	for (auto iter = newUnits.begin(); iter != newUnits.end();)
	{
		Unit* unit = *iter;
		bool isPlayer = unit == playerState[0].unit || unit == playerState[1].unit;

		if (!isPlayer && !unit->persistentOnChangeMap)
		{
			CALL_LUA_FUNC2(unit->scriptClass, "onDelete");
			delete unit;
			iter = newUnits.erase(iter);
		}
		else
		{
			++iter;
		}
	}

	deleteNonPersistentUnits();

	projectilePool.clear();
	projectilePool.resize(maxProjectileCount);
	projectiles.clear();
	freeProjectiles.clear();
	freeProjectiles.reserve(maxProjectileCount);

	for (auto& proj : projectilePool)
		freeProjectiles.push_back(&proj);

	currentMapIndex = (u32)index;
	map = newMap;
	int layerIndex = 0;

	for (auto& layer : map->layers)
	{
		TilemapLayer* layerTiles = new TilemapLayer();

		layerTiles->name = layer.name;
		layerTiles->tilemapLayerResource = &layer;
		layerTiles->layerIndex = layerIndex;
		layerTiles->root = new Sprite();
		auto speedIter = layer.properties.find("speed");

		if (speedIter != layer.properties.end())
			layerTiles->speed = atof(speedIter->second.c_str());

		newUnits.push_back(layerTiles);

		for (auto& obj : layer.objects)
		{
			switch (obj.type)
			{
			case TilemapObject::Type::Polygon:
				break;					
			case TilemapObject::Type::Polyline:
				break;					
			case TilemapObject::Type::Rect:
				break;					
			case TilemapObject::Type::Ellipse:
				break;					
			case TilemapObject::Type::Tile:
				break;					
			case TilemapObject::Type::Text:
				break;					
			case TilemapObject::Type::Point:
			{
				auto& unitClass = obj.typeString;

				if (unitClass == "")
				{
					auto unitIter = obj.properties.find("unit");

					if (unitIter == obj.properties.end())
					{
						LOG_WARN("Map object '{}' has no unit property", obj.name);
						break;
					}

					auto unitPath = unitIter->second;
					//TODO: use fs lexical
					replaceAll(unitPath, "\\/", "/");
					replaceAll(unitPath, "\"", "");
					Unit* unit = createUnit(resourceLoader->loadUnit(unitPath));

					if (unit)
					{
						unit->load(obj);
						unit->layerIndex = layerIndex;
					}
				}

				break;
			}
			}
		}

		++layerIndex;
	}

	LOG_INFO("Packing atlas images...");

	if (!graphics->atlas->pack())
		LOG_ERROR("Atlas packing reported errors after loading map");

	LOG_INFO("Computing sprite params after packing...");

	for (auto& spriteResource : resourceLoader->sprites)
	{
		spriteResource->computeParamsAfterAtlasGeneration();
	}

	cameraState.position.clear();

	return true;
}

bool Game::changeMapByName(const std::string& name)
{
	for (size_t i = 0; i < maps.size(); ++i)
	{
		if (maps[i].first == name)
		{
			return changeMapByIndex(i);
		}
	}

	LOG_ERROR("Map named `{}` not found", name);

	return false;
}

void Game::setScreenActive(const std::string& name, bool activate)
{
	for (auto& scr : gameScreens)
	{
		if (scr->name == name)
		{
			scr->active = activate;
			if (activate)
			{
				CALL_LUA_FUNC2(scr->scriptClass, "onActivate");
			}
			else
			{
				CALL_LUA_FUNC2(scr->scriptClass, "onDeactivate");
			}

			break;
		}
	}
}

Unit* Game::createUnit(UnitResource* unitResource)
{
	Unit* unit = nullptr;

	if (!unitResource)
		return nullptr;

	if (unitResource->className == "")
	{
		unit = new Unit();
	}
	else
	{
		if (unitResource->className == "ParticleSystem")
		{
			unit = new ParticleSystem();
		}
	}

	if (!unit)
	{
		LOG_ERROR("Unknown unit className '{}' for resource '{}'", unitResource->className, unitResource->path);
		return nullptr;
	}

	unit->initializeFrom(unitResource);
	newUnits.push_back(unit);

	return unit;
}

Weapon* Game::createWeapon(const std::string& weaponResPath, struct Unit* unit, struct Sprite* sprite)
{
	Weapon* weapon = new Weapon();
	auto weaponRes = resourceLoader->loadWeapon(weaponResPath);

	if (!weaponRes)
	{
		LOG_ERROR("Cannot create weapon '{}'", weaponResPath);
		delete weapon;
		return nullptr;
	}

	weapon->parentUnit = unit;
	weapon->attachTo = sprite;
	weapon->initializeFrom(weaponRes);

	return weapon;
}

Projectile* Game::newProjectile()
{
	if (freeProjectiles.empty())
		return nullptr;

	Projectile* proj = freeProjectiles.back();
	freeProjectiles.pop_back();
	proj->used = true;
	projectiles.push_back(proj);
	return proj;
}

std::vector<Projectile*>::iterator Game::releaseProjectile(Projectile* proj)
{
	if (!proj)
		return projectiles.end();

	bool wasUsed = proj->used;
	proj->used = false;

	if (wasUsed)
		freeProjectiles.push_back(proj);

	auto iter = std::find(projectiles.begin(), projectiles.end(), proj);

	if (iter != projectiles.end())
	{
		CALL_LUA_FUNC2((*iter)->scriptClass, "onDelete");
		return projectiles.erase(iter);
	}

	return projectiles.end();
}

Unit* Game::findUnitById(u32 id)
{
	for (auto& unit : units)
	{
		if (unit->id == id) return unit;
	}

	return nullptr;
}

Unit* Game::findUnitByName(const std::string& name)
{
	for (auto& unit : units)
	{
		if (unit->name == name) return unit;
	}

	return nullptr;
}

GameScreen* Game::findGameScreenById(u32 id)
{
	for (auto& gs : gameScreens)
	{
		if (gs->id == id) return gs;
	}

	return nullptr;
}

}
