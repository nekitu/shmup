#pragma once
#include <string>
#include "types.h"
#include "vec2.h"
#include "transform.h"
#include "resources/sprite_resource.h"
#include "color.h"

namespace engine
{
struct Sprite
{
	std::string name;
	struct SpriteResource* spriteResource = nullptr;
	struct Unit* unit = nullptr;
	struct Sprite* parent = nullptr;
	std::string parentName;
	std::vector<struct Sprite*> children;
	Vec2 position;
	Vec2 scale = { 1.0f, 1.0f }; // scale is positive only, use flip to mirror sprite
	Vec2 pivot = { 0.5f, 0.5f }; // normalized pivot inside the frame, (0.5, 0.5) is center
	bool verticalFlip = false;
	bool horizontalFlip = false;
	f32 rotation = 0;
	Mat2x3 worldMatrix;
	Mat2x3 inverseWorldMatrix;
	Vec2 worldPosition;
	f32 worldRotation = 0;
	Vec2 worldScale = { 1.0f, 1.0f };
	Vec2 worldQuad[4];
	Vec2 screenQuad[4];
	Vec2 shadowQuad[4];
	Rect localRect;
	Rect rect;
	Rect uvRect;
	Rect shadowRect;
	u32 orderIndex = 0;
	bool visible = true;
	bool collide = true;
	bool shadow = false;
	bool selected = false;
	f32 health = 100;
	f32 maxHealth = 100;
	f32 damage = 1.0f;
	Color defaultColor = Color::black;
	Color color = Color::black;
	ColorMode colorMode = ColorMode::Add;
	bool relativeToRoot = true;
	std::vector<u32> palette;
	u32 paletteSlot = 0;

	Color hitColor = Color::red;
	ColorMode hitOldColorMode = ColorMode::Add;
	//TODO: could be in SpriteInstanceResource, if you want hit flash customizable per instance and not global same parameters
	f32 hitColorFlashSpeed = 20.0f;
	f32 hitFlashCount = 5;

	bool hitFlashActive = false;
	f32 hitColorTimer = 0.0f;
	f32 currentHitFlashCount = 0;

	std::string currentFrameAnimationName;
	SpriteFrameAnimation* frameAnimation = nullptr;
	f32 animationFrame = 0;
	u32 animationRepeatCount = 0;
	f32 animationDirection = 1;
	bool animationIsActive = true;

	static std::vector<Sprite*> allSprites;

	Sprite();
	virtual ~Sprite();
	void copyFrom(Sprite* other);
	void initializeFrom(struct SpriteInstanceResource* res);
	void initializeFromSpriteResource(struct SpriteResource* res);
	void updateWorldTransform(const Mat2x3& parentWorld);
	void computeScreenRects();
	Vec2 getPivotOffset() const;
	Vec2 localToWorld(const Vec2& localPoint) const;
	Vec2 worldToLocal(const Vec2& worldPoint) const;
	bool isOpaqueAtWorld(const Vec2& worldPoint) const;
	void update(struct Game* game);
	void renderBox(struct Graphics* gfx);
	void renderShadow(struct Graphics* gfx);
	void render(struct Graphics* gfx);
	void setFrameAnimation(const std::string& name);
	void play();
	void hit(f32 hitDamage);
	f32 getFrameFromAngle(f32 angle);
	void setFrameAnimationFromAngle(f32 angle);
	bool checkPixelCollision(Sprite* other, Vec2& outCollisionCenter);
	void copyPaletteFromResource();
	void setPaletteEntry(u32 index, const Color& newColor);
};

}
