#include "sprite.h"
#include "game.h"
#include "resources/sprite_resource.h"
#include "resources/unit_resource.h"
#include "sprite.h"
#include "graphics.h"
#include <assert.h>
#include "image_atlas.h"
#include <cmath>
#include "utils.h"

namespace engine
{
std::vector<Sprite*> Sprite::allSprites;

Sprite::Sprite()
{
	allSprites.push_back(this);
}

Sprite::~Sprite()
{
	auto iter = std::find(allSprites.begin(), allSprites.end(), this);

	if (iter != allSprites.end())
	{
		allSprites.erase(iter);
	}
}

void Sprite::copyFrom(Sprite* other)
{
	name = other->name;
	parentName = other->parentName;
	spriteResource = other->spriteResource;
	position = other->position;
	scale = other->scale;
	pivot = other->pivot;
	verticalFlip = other->verticalFlip;
	horizontalFlip = other->horizontalFlip;
	rotation = other->rotation;
	orderIndex = other->orderIndex;
	visible = other->visible;
	shadow = other->shadow;
	collide = other->collide;
	health = other->health;
	damage = other->damage;
	defaultColor = other->defaultColor;
	color = other->color;
	colorMode = other->colorMode;
	relativeToRoot = other->relativeToRoot;
	hitColor = other->hitColor;
	hitOldColorMode = other->hitOldColorMode;
	hitColorFlashSpeed = other->hitColorFlashSpeed;
	hitFlashCount = other->hitFlashCount;
	hitFlashActive = other->hitFlashActive;
	hitColorTimer = other->hitColorTimer;
	currentHitFlashCount = other->currentHitFlashCount;
	frameAnimation = other->frameAnimation;
	animationFrame = other->animationFrame;
	animationRepeatCount = other->animationRepeatCount;
	animationDirection = other->animationDirection;
	animationIsActive = other->animationIsActive;

	if (other->spriteResource->paletteInfo.isPaletted)
		paletteSlot = Game::instance->graphics->allocPaletteSlot();

	play();
}

void Sprite::initializeFrom(SpriteInstanceResource* res)
{
	name = res->name;
	parentName = res->parentName;
	spriteResource = res->spriteResource;
	position = res->position;
	scale = res->scale;
	pivot = res->pivot;
	verticalFlip = res->verticalFlip;
	horizontalFlip = res->horizontalFlip;
	rotation = res->rotation;
	orderIndex = res->orderIndex;
	defaultColor = color = res->color;
	colorMode = res->colorMode;
	hitColor = res->hitColor;
	visible = res->visible;
	shadow = res->shadow;
	maxHealth = health = res->health;
	damage = res->damage;
	relativeToRoot = res->relativeToRoot;
	animationFrame = 0;
	animationRepeatCount = 0;
	animationDirection = 1;
	animationIsActive = true;

	if (!spriteResource)
	{
		LOG_ERROR("Sprite '{}' has no sprite resource", name);
		visible = false;
		return;
	}

	if (res->spriteResource->paletteInfo.isPaletted)
	{
		paletteSlot = Game::instance->graphics->allocPaletteSlot();

		if (paletteSlot == ~0u)
		{
			LOG_WARN("Sprite '{}': no free palette slots", name);
			paletteSlot = 0;
		}
	}

	std::string animName = res->animationName;

	if (animName.empty() && res->animations.size())
	{
		animName = res->animations.begin()->first;
	}

	setFrameAnimation(animName);
}

void Sprite::initializeFromSpriteResource(SpriteResource* res)
{
	spriteResource = res;
	defaultColor = color = res->color;
	colorMode = res->colorMode;
	animationFrame = 0;
	animationRepeatCount = 0;
	animationDirection = 1;
	animationIsActive = true;

	if (res->paletteInfo.isPaletted)
		paletteSlot = Game::instance->graphics->allocPaletteSlot();

	std::string animName;

	if (res->frameAnimations.size())
	{
		animName = res->frameAnimations.begin()->first;
	}

	setFrameAnimation(animName);
}

Vec2 Sprite::getPivotOffset() const
{
	if (!spriteResource)
		return Vec2();

	return Vec2(
		(pivot.x - 0.5f) * spriteResource->frameWidth,
		(pivot.y - 0.5f) * spriteResource->frameHeight);
}

void Sprite::updateWorldTransform(const Mat2x3& parentWorld)
{
	Vec2 parentScale = parent ? parent->worldScale : Vec2(1.0f, 1.0f);
	f32 parentRotation = parent ? parent->worldRotation : 0.0f;

	worldPosition = parentWorld.transform(position);
	worldRotation = parentRotation + rotation;
	worldScale = parentScale * scale;
	worldMatrix = Mat2x3::makeFromPRS(worldPosition, worldRotation, worldScale);
	inverseWorldMatrix = worldMatrix.inverse();

	if (spriteResource)
	{
		Vec2 halfSize(spriteResource->frameWidth * 0.5f, spriteResource->frameHeight * 0.5f);
		Vec2 pivotOffset = getPivotOffset();
		Vec2 localQuad[4] =
		{
			Vec2(-halfSize.x, -halfSize.y) - pivotOffset,
			Vec2(halfSize.x, -halfSize.y) - pivotOffset,
			Vec2(halfSize.x, halfSize.y) - pivotOffset,
			Vec2(-halfSize.x, halfSize.y) - pivotOffset
		};

		for (i32 i = 0; i < 4; ++i)
		{
			worldQuad[i] = worldMatrix.transform(localQuad[i]);
		}
	}
}

void Sprite::computeScreenRects()
{
	if (!spriteResource)
		return;

	u32 layerIndex = unit ? unit->layerIndex : 0;

	localRect.set(worldQuad[0].x, worldQuad[0].y, 0.0f, 0.0f);

	for (i32 i = 1; i < 4; ++i)
	{
		localRect.add(worldQuad[i]);
	}

	localRect.x = roundf(localRect.x);
	localRect.y = roundf(localRect.y);
	localRect.width = roundf(localRect.width);
	localRect.height = roundf(localRect.height);

	for (i32 i = 0; i < 4; ++i)
	{
		screenQuad[i] = Game::instance->worldToScreen(worldQuad[i], layerIndex);
	}

	rect.set(screenQuad[0].x, screenQuad[0].y, 0.0f, 0.0f);

	for (i32 i = 1; i < 4; ++i)
	{
		rect.add(screenQuad[i]);
	}

	rect.x = roundf(rect.x);
	rect.y = roundf(rect.y);
	rect.width = roundf(rect.width);
	rect.height = roundf(rect.height);

	f32 flipV = verticalFlip ? -1.0f : 1.0f;
	f32 flipH = horizontalFlip ? -1.0f : 1.0f;

	if (unit && unit->root && this != unit->root)
	{
		if (unit->root->verticalFlip) flipV *= -1.0f;
		if (unit->root->horizontalFlip) flipH *= -1.0f;
	}

	Rect uvRc = spriteResource->getFrameUvRect((u32)animationFrame);

	if (flipV < 0.0f)
	{
		uvRc.y = uvRc.bottom();
		uvRc.height *= -1.0f;
	}

	if (flipH < 0.0f)
	{
		uvRc.x = uvRc.right();
		uvRc.width *= -1.0f;
	}

	uvRect = uvRc;

	for (i32 i = 0; i < 4; ++i)
	{
		shadowQuad[i] = screenQuad[i];
	}

	if (unit && unit->unitResource)
	{
		Vec2 center = rect.center();
		Vec2 offset = unit->unitResource->shadowOffset;
		f32 shadowScale = unit->unitResource->shadowScale;

		for (i32 i = 0; i < 4; ++i)
		{
			shadowQuad[i] = center + (screenQuad[i] - center) * shadowScale + offset;
		}
	}

	shadowRect.set(shadowQuad[0].x, shadowQuad[0].y, 0.0f, 0.0f);

	for (i32 i = 1; i < 4; ++i)
	{
		shadowRect.add(shadowQuad[i]);
	}

	shadowRect.x = roundf(shadowRect.x);
	shadowRect.y = roundf(shadowRect.y);
	shadowRect.width = roundf(shadowRect.width);
	shadowRect.height = roundf(shadowRect.height);
}

Vec2 Sprite::localToWorld(const Vec2& localPoint) const
{
	return worldMatrix.transform(localPoint);
}

Vec2 Sprite::worldToLocal(const Vec2& worldPoint) const
{
	return inverseWorldMatrix.transform(worldPoint);
}

bool Sprite::isOpaqueAtWorld(const Vec2& worldPoint) const
{
	if (!spriteResource || !spriteResource->image || !spriteResource->image->valid)
		return false;

	if (!spriteResource->frameWidth || !spriteResource->frameHeight)
		return false;

	Vec2 local = inverseWorldMatrix.transform(worldPoint) + getPivotOffset();
	i32 px = (i32)floorf(local.x + spriteResource->frameWidth * 0.5f);
	i32 py = (i32)floorf(local.y + spriteResource->frameHeight * 0.5f);
	bool flipH = horizontalFlip;
	bool flipV = verticalFlip;

	if (unit && unit->root && this != unit->root)
	{
		if (unit->root->horizontalFlip) flipH = !flipH;
		if (unit->root->verticalFlip) flipV = !flipV;
	}

	if (px < 0 || py < 0 || px >= (i32)spriteResource->frameWidth || py >= (i32)spriteResource->frameHeight)
		return false;

	if (flipH) px = (i32)spriteResource->frameWidth - 1 - px;
	if (flipV) py = (i32)spriteResource->frameHeight - 1 - py;

	Rect frmRc = spriteResource->getSheetFramePixelRect((u32)animationFrame);
	auto p = spriteResource->image->getPixelAddr((u32)(frmRc.x + px), (u32)(frmRc.y + py));

	return p[3] != 0;
}

void Sprite::update(struct Game* game)
{
	f32 deltaTime = game->deltaTime;

	if (unit)
	{
		if (unit->isPlayer())
			deltaTime = game->realDeltaTime;
	}

	// update the sprite frame animation
	if (frameAnimation && animationIsActive)
	{
		if (frameAnimation->type == SpriteFrameAnimation::Type::Reversed)
		{
			animationDirection = -1;
		}

		animationFrame += (f32)frameAnimation->framesPerSecond * deltaTime * animationDirection;

		f32 frame = (i32)animationFrame;
		bool reachedEnd = false;
		u32 freezeFrame = 0;

		if (frameAnimation->type == SpriteFrameAnimation::Type::Normal)
		{
			if (frame > frameAnimation->startFrame + frameAnimation->frameCount - 1)
			{
				animationFrame = frameAnimation->startFrame;
				freezeFrame = frameAnimation->startFrame + frameAnimation->frameCount - 1;
				reachedEnd = true;
			}
		}
		else if (frameAnimation->type == SpriteFrameAnimation::Type::Reversed)
		{
			if (frame < frameAnimation->startFrame)
			{
				animationFrame = frameAnimation->startFrame + frameAnimation->frameCount - 1;
				freezeFrame = frameAnimation->startFrame;
				reachedEnd = true;
			}
		}
		else if (frameAnimation->type == SpriteFrameAnimation::Type::PingPong)
		{
			if (animationDirection > 0 && frame > frameAnimation->startFrame + frameAnimation->frameCount - 1)
			{
				animationFrame = frameAnimation->startFrame + frameAnimation->frameCount - 1;
				animationDirection = -1;
				reachedEnd = true;
			}
			else if (animationDirection < 0 && frame < frameAnimation->startFrame)
			{
				animationFrame = frameAnimation->startFrame;
				animationDirection = 1;
				reachedEnd = true;
			}

			if (animationDirection > 0)
				freezeFrame = frameAnimation->startFrame + frameAnimation->frameCount - 1;
			else
				freezeFrame = frameAnimation->startFrame;
		}

		if (reachedEnd && frameAnimation->repeatCount != 0)
		{
			animationRepeatCount++;

			if (animationRepeatCount >= frameAnimation->repeatCount)
			{
				animationFrame = freezeFrame;
				animationIsActive = false;
			}
		}
	}

	// update hit color
	if (hitFlashActive)
	{
		color = defaultColor + (hitColor - defaultColor) * hitColorTimer;
		hitColorTimer += hitColorFlashSpeed * deltaTime;

		if (hitColorTimer > 1.0f)
		{
			hitColorTimer = 0.0;
			currentHitFlashCount++;

			if (currentHitFlashCount >= hitFlashCount)
			{
				hitFlashActive = false;
				colorMode = hitOldColorMode;
				color = defaultColor;
			}
		}
	}

	// standalone sprites, like beam parts, are not part of a unit hierarchy
	if (!unit && spriteResource)
	{
		f32 flipV = verticalFlip ? -1.0f : 1.0f;
		f32 flipH = horizontalFlip ? -1.0f : 1.0f;
		Rect uvRc = spriteResource->getFrameUvRect((u32)animationFrame);

		if (flipV < 0.0f)
		{
			uvRc.y = uvRc.bottom();
			uvRc.height *= -1.0f;
		}

		if (flipH < 0.0f)
		{
			uvRc.x = uvRc.right();
			uvRc.width *= -1.0f;
		}

		uvRect = uvRc;
	}
}

void Sprite::renderBox(Graphics* gfx)
{
	if (!visible) return;
	if (!spriteResource) return;
	auto& contourRect = rect;

	gfx->atlasTextureIndex = spriteResource->image->atlasTexture->textureIndex;
	gfx->color = Color(0, 1, 0, 1).getRgba();
	gfx->colorMode = (u32)ColorMode::Set;
	gfx->drawRect(contourRect, 2);
}

void Sprite::renderShadow(Graphics* gfx)
{
	if (!visible) return;
	if (!shadow) return;
	if (!spriteResource || !spriteResource->image || !spriteResource->image->valid) return;

	gfx->atlasTextureIndex = spriteResource->image->atlasTexture->textureIndex;
	gfx->color = 0x00FFFFFF;
	gfx->colorMode = (u32)ColorMode::Sub;

	gfx->drawCustomQuad(
		shadowQuad[0],
		shadowQuad[1],
		shadowQuad[2],
		shadowQuad[3],
		uvRect,
		spriteResource->image->rotated);
}

void Sprite::render(Graphics* gfx)
{
	if (!visible) return;
	if (!spriteResource || !spriteResource->image || !spriteResource->image->valid) return;

	gfx->color = color.getRgba();
	gfx->colorMode = (u32)colorMode;
	auto usePalette = spriteResource->paletteInfo.isPaletted;
	gfx->currentGpuProgram->setUIntValue((u32)usePalette, "usePalette");

	if (usePalette)
	{
		gfx->currentGpuProgram->setUIntArrayValue(palette.size(), palette.data(), "palette");
	}

	if (unit)
	{
		gfx->drawCustomQuad(
			screenQuad[0],
			screenQuad[1],
			screenQuad[2],
			screenQuad[3],
			uvRect,
			spriteResource->image->rotated);
	}
	else if (rotation != 0.0f)
	{
		gfx->drawRotatedQuad(rect, uvRect, spriteResource->image->rotated, rotation);
	}
	else
	{
		gfx->drawQuad(rect, uvRect, spriteResource->image->rotated);
	}

	if (usePalette)
	{
		gfx->currentGpuProgram->setUIntValue(0, "usePalette");
	}
}

void Sprite::setFrameAnimation(const std::string& name)
{
	if (spriteResource && spriteResource->frameAnimations.size())
	{
		currentFrameAnimationName = name;
		auto animIter = spriteResource->frameAnimations.find(name);
		frameAnimation = animIter != spriteResource->frameAnimations.end() ? animIter->second : nullptr;

		if (!frameAnimation)
		{
			currentFrameAnimationName = "default";
			auto iter = spriteResource->frameAnimations.find(currentFrameAnimationName);
			frameAnimation = iter != spriteResource->frameAnimations.end() ? iter->second : nullptr;
		}

		play();
	}
}

void Sprite::play()
{
	if (!frameAnimation) return;
	animationDirection = 1;
	animationIsActive = true;
	animationFrame = frameAnimation->startFrame;
}

void Sprite::hit(f32 hitDamage)
{
	health -= hitDamage;
	clampValue(health, 0, maxHealth);
	if (hitFlashActive || health == 0) return;
	hitFlashActive = true;
	hitOldColorMode = colorMode;
	colorMode = ColorMode::Add;
	hitColorTimer = 0.0f;
	currentHitFlashCount = 0;
}

bool Sprite::checkPixelCollision(Sprite* other, Vec2& outCollisionCenter)
{
	if (!visible || !other || !other->visible)
		return false;

	if (!spriteResource || !other->spriteResource)
		return false;

	Rect partRc;

	partRc.x = fmaxf(rect.x, other->rect.x);
	partRc.y = fmaxf(rect.y, other->rect.y);
	partRc.width = floorf(fminf(rect.right(), other->rect.right()) - partRc.x);
	partRc.height = floorf(fminf(rect.bottom(), other->rect.bottom()) - partRc.y);

	if (partRc.width < 1.0f || partRc.height < 1.0f)
		return false;

	i32 x0 = (i32)ceilf(partRc.x);
	i32 y0 = (i32)ceilf(partRc.y);
	i32 x1 = (i32)floorf(partRc.right());
	i32 y1 = (i32)floorf(partRc.bottom());
	u32 layer1 = unit ? unit->layerIndex : 0;
	u32 layer2 = other->unit ? other->unit->layerIndex : 0;

	for (i32 y = y0; y < y1; ++y)
	{
		for (i32 x = x0; x < x1; ++x)
		{
			Vec2 screenPoint((f32)x + 0.5f, (f32)y + 0.5f);
			Vec2 world1 = Game::instance->screenToWorld(screenPoint, layer1);
			Vec2 world2 = Game::instance->screenToWorld(screenPoint, layer2);

			if (isOpaqueAtWorld(world1) && other->isOpaqueAtWorld(world2))
			{
				outCollisionCenter = partRc.center();
				return true;
			}
		}
	}

	return false;
}

void Sprite::copyPaletteFromResource()
{
	palette = spriteResource->paletteInfo.colors;
}

void Sprite::setPaletteEntry(u32 index, const Color& newColor)
{
	palette[index] = newColor.getRgba();
}

f32 Sprite::getFrameFromAngle(f32 angle)
{
	return (f32)(spriteResource->frameCount - 1) * fabs(angle) / 360.0f;
}

void Sprite::setFrameAnimationFromAngle(f32 angle)
{
	if (!spriteResource->rotationAnimCount) return;

	// correct it, since our origin is at left-top
	angle -= 180;
	angle = fmod(fabs(angle), 360);

	i32 idx = (f32)(spriteResource->rotationAnimCount - 1) * angle / 360.0f;
	f32 relFrame = frameAnimation ? animationFrame - frameAnimation->startFrame : 0;

	setFrameAnimation(spriteResource->rotationAnimPrefix + std::to_string(idx));

	if (frameAnimation)
	{
		animationFrame = frameAnimation->startFrame + relFrame;
	}
}

}
