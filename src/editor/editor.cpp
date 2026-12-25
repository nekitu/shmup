#include "editor.h"
#include "editor_platform.h"
#include "json_theme_loader.h"
#include "horus.h"

#include "engine/game.h"
#include "engine/graphics.h"
#include "engine/resource_loader.h"
#include "engine/unit.h"
#include "engine/sprite.h"
#include "engine/resources/unit_resource.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace editor
{
namespace
{
const char* defaultThemeRelativePath = "themes/default.theme.json";
const f32 logAutoScrollSlope = 5.0f;
const u32 maxLogLines = 500;

struct LogLine
{
	enum class Level
	{
		Info,
		Warning,
		Error
	};

	Level level = Level::Info;
	std::string text;
};

struct SceneTreeRow
{
	enum class Type
	{
		Unit,
		Sprite
	};

	Type type = Type::Unit;
	engine::Unit* unit = nullptr;
	engine::Sprite* sprite = nullptr;
	u32 depth = 0;
	std::string label;
};

static bool containsInsensitive(const std::string& haystack, const char* needle)
{
	if (!needle || !needle[0])
		return true;

	std::string hay = haystack;
	std::string ned = needle;

	std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	std::transform(ned.begin(), ned.end(), ned.begin(), [](unsigned char c) { return (char)std::tolower(c); });

	return hay.find(ned) != std::string::npos;
}

static hui::Color themeLabelTextColor()
{
	hui::WidgetElementInfo info;
	hui::themeGetWidgetElementInfo(hui::WidgetElementId::LabelBody, hui::WidgetStateType::Normal, info);
	return info.textColor;
}

static const char* unitTypeName(engine::Unit* unit)
{
	if (!unit)
		return "None";

	if (!unit->unitResource)
		return "Tilemap Layer";

	switch (unit->unitResource->unitType)
	{
	case engine::UnitType::Player: return "Player";
	case engine::UnitType::Enemy: return "Enemy";
	case engine::UnitType::Item: return "Item";
	case engine::UnitType::PlayerProjectile: return "Player Projectile";
	case engine::UnitType::EnemyProjectile: return "Enemy Projectile";
	case engine::UnitType::TilemapLayer: return "Tilemap Layer";
	case engine::UnitType::None:
	default: return "Unit";
	}
}

static void appendLog(Editor::Impl& state, LogLine::Level level, const std::string& text);
}

struct Editor::Impl
{
	engine::Game* game = nullptr;
	bool enabled = false;
	bool initialized = false;
	hui::Settings settings;
	hui::HContext context = nullptr;
	hui::HTheme theme = nullptr;
	hui::HNativeWindow mainWindow = nullptr;
	GpuTexture* atlasTexture = nullptr;
	f32 menuBarHeight = 30.0f;

	hui::Point treeScroll;
	hui::Point inspectorScroll;
	hui::Point logScroll;
	hui::HierarchyDragState treeDrag;
	std::vector<SceneTreeRow> treeRows;
	char sceneTreeSearch[128] = { 0 };

	engine::Unit* selectedUnit = nullptr;
	engine::Sprite* selectedSprite = nullptr;
	std::unordered_set<u64> collapsedUnits;
	std::unordered_set<engine::Sprite*> collapsedSprites;

	bool showGame = true;
	bool showSceneTree = true;
	bool showInspector = true;
	bool showLog = true;

	hui::Rect gameViewportRect;

	std::vector<LogLine> log;
	bool logAutoScroll = true;
};

namespace
{
void appendLog(Editor::Impl& state, LogLine::Level level, const std::string& text)
{
	LogLine line;
	line.level = level;
	line.text = text;
	state.log.push_back(line);

	if (state.log.size() > maxLogLines)
		state.log.erase(state.log.begin());

	if (state.logAutoScroll)
		state.logScroll.y = 1e9f;
}

void buildDefaultLayout(hui::DockNodeId root)
{
	hui::DockNodeId menuNode, contentNode;
	hui::dockNodeSplit(root, hui::DockNodeSplitType::Top, 0.08f, &menuNode, &contentNode);
	hui::dockNodeSetWindow(menuNode, "menu");
	hui::dockNodeSetDockArea(contentNode);

	hui::DockNodeId leftNode, restNode;
	hui::dockNodeSplit(contentNode, hui::DockNodeSplitType::Left, 0.20f, &leftNode, &restNode);
	hui::dockNodeSetWindow(leftNode, "scene_tree");

	hui::DockNodeId centerNode, rightNode;
	hui::dockNodeSplit(restNode, hui::DockNodeSplitType::Right, 0.75f, &centerNode, &rightNode);
	hui::dockNodeSetWindow(rightNode, "inspector");

	hui::DockNodeId gameNode, logNode;
	hui::dockNodeSplit(centerNode, hui::DockNodeSplitType::Top, 0.70f, &gameNode, &logNode);
	hui::dockNodeSetWindow(gameNode, "game");
	hui::dockNodeSetWindow(logNode, "log");

	hui::dockNodeLayoutRecalculate();
}

void validateSelection(Editor::Impl& state)
{
	if (!state.selectedUnit)
	{
		state.selectedSprite = nullptr;
		return;
	}

	auto& units = state.game->units;

	if (std::find(units.begin(), units.end(), state.selectedUnit) == units.end())
	{
		state.selectedUnit = nullptr;
		state.selectedSprite = nullptr;
		return;
	}

	if (state.selectedSprite
		&& std::find(state.selectedUnit->sprites.begin(), state.selectedUnit->sprites.end(), state.selectedSprite) == state.selectedUnit->sprites.end())
	{
		state.selectedSprite = nullptr;
	}
}

void collectSpriteRows(Editor::Impl& state, engine::Unit* unit, engine::Sprite* sprite, u32 depth)
{
	if (!sprite)
		return;

	SceneTreeRow row;
	row.type = SceneTreeRow::Type::Sprite;
	row.unit = unit;
	row.sprite = sprite;
	row.depth = depth;
	row.label = sprite->name.empty() ? "Sprite" : sprite->name;
	state.treeRows.push_back(std::move(row));

	if (state.collapsedSprites.count(sprite) == 0)
	{
		for (engine::Sprite* child : sprite->children)
			collectSpriteRows(state, unit, child, depth + 1);
	}
}

void buildSceneTreeRows(Editor::Impl& state)
{
	state.treeRows.clear();

	for (engine::Unit* unit : state.game->units)
	{
		if (!unit)
			continue;

		bool unitMatches = containsInsensitive(unit->name, state.sceneTreeSearch);

		if (!unitMatches && state.sceneTreeSearch[0] == 0)
			unitMatches = true;

		if (!unitMatches && state.sceneTreeSearch[0] != 0)
		{
			for (engine::Sprite* sprite : unit->sprites)
			{
				if (sprite && containsInsensitive(sprite->name, state.sceneTreeSearch))
				{
					unitMatches = true;
					break;
				}
			}
		}

		if (!unitMatches)
			continue;

		SceneTreeRow row;
		row.type = SceneTreeRow::Type::Unit;
		row.unit = unit;
		row.depth = 0;

		if (!unit->name.empty())
			row.label = unit->name;
		else
			row.label = "Unit #" + std::to_string(unit->id);

		state.treeRows.push_back(std::move(row));

		if (state.collapsedUnits.count(unit->id) == 0)
		{
			bool hasRoots = false;

			for (engine::Sprite* sprite : unit->sprites)
			{
				if (sprite && sprite->parent == nullptr)
				{
					collectSpriteRows(state, unit, sprite, 1);
					hasRoots = true;
				}
			}

			if (!hasRoots && unit->root)
				collectSpriteRows(state, unit, unit->root, 1);
		}
	}
}

u32 sceneTreeItemCount(void* userData)
{
	auto state = (Editor::Impl*)userData;
	return (u32)state->treeRows.size();
}

bool sceneTreeItemInfo(void* userData, u32 index, hui::HierarchyItemInfo& outItem)
{
	auto& state = *(Editor::Impl*)userData;

	if (index >= state.treeRows.size())
		return false;

	const SceneTreeRow& row = state.treeRows[index];

	outItem.label = row.label.c_str();
	outItem.depth = row.depth;
	outItem.flags = hui::HierarchyItemFlags::None;

	bool hasChildren = false;
	bool expanded = true;

	if (row.type == SceneTreeRow::Type::Unit)
	{
		hasChildren = row.unit && !row.unit->sprites.empty();
		expanded = row.unit && state.collapsedUnits.count(row.unit->id) == 0;
	}
	else if (row.type == SceneTreeRow::Type::Sprite)
	{
		hasChildren = row.sprite && !row.sprite->children.empty();
		expanded = row.sprite && state.collapsedSprites.count(row.sprite) == 0;
	}

	if (hasChildren)
		outItem.flags |= hui::HierarchyItemFlags::HasChildren;

	if (expanded)
		outItem.flags |= hui::HierarchyItemFlags::Expanded;

	if (row.unit == state.selectedUnit && row.sprite == state.selectedSprite)
		outItem.flags |= hui::HierarchyItemFlags::Selected;

	return true;
}

void selectSceneTreeRow(Editor::Impl& state, i32 rowIndex)
{
	if (rowIndex < 0 || rowIndex >= (i32)state.treeRows.size())
		return;

	const SceneTreeRow& row = state.treeRows[rowIndex];
	state.selectedUnit = row.unit;
	state.selectedSprite = row.sprite;
	appendLog(state, LogLine::Level::Info, "Selected: " + row.label);
	hui::forceRepaint();
}

void drawSceneTree(Editor::Impl& state)
{
	validateSelection(state);

	hui::textInput("##sceneTreeSearch", state.sceneTreeSearch, (u32)sizeof(state.sceneTreeSearch), hui::TextInputFlags::None, "Search units...");
	hui::line();

	buildSceneTreeRows(state);

	hui::HierarchyDataSource treeSource;
	treeSource.userData = &state;
	treeSource.getItemCount = sceneTreeItemCount;
	treeSource.getItem = sceneTreeItemInfo;
	treeSource.leftIconCount = 0;

	hui::HierarchyResult tree = hui::hierarchy("##sceneTreeHierarchy", treeSource, state.treeScroll, 0.0f, 0.0f, nullptr, &state.treeDrag);

	if (tree.arrowClicked >= 0 && tree.arrowClicked < (i32)state.treeRows.size())
	{
		const SceneTreeRow& row = state.treeRows[tree.arrowClicked];

		if (row.type == SceneTreeRow::Type::Unit && row.unit)
		{
			if (state.collapsedUnits.count(row.unit->id))
				state.collapsedUnits.erase(row.unit->id);
			else
				state.collapsedUnits.insert(row.unit->id);
		}
		else if (row.type == SceneTreeRow::Type::Sprite && row.sprite)
		{
			if (state.collapsedSprites.count(row.sprite))
				state.collapsedSprites.erase(row.sprite);
			else
				state.collapsedSprites.insert(row.sprite);
		}

		selectSceneTreeRow(state, tree.arrowClicked);
		hui::windowReleaseCapture();
		hui::forceRepaint();
	}
	else if (tree.clicked >= 0)
	{
		selectSceneTreeRow(state, tree.clicked);
	}
	else if (tree.keyFocusRow >= 0)
	{
		selectSceneTreeRow(state, tree.keyFocusRow);
	}

	if (tree.keyCollapseRow >= 0 && tree.keyCollapseRow < (i32)state.treeRows.size())
	{
		const SceneTreeRow& row = state.treeRows[tree.keyCollapseRow];

		if (row.type == SceneTreeRow::Type::Unit && row.unit)
			state.collapsedUnits.insert(row.unit->id);
		else if (row.type == SceneTreeRow::Type::Sprite && row.sprite)
			state.collapsedSprites.insert(row.sprite);

		hui::forceRepaint();
	}

	if (tree.keyExpandRow >= 0 && tree.keyExpandRow < (i32)state.treeRows.size())
	{
		const SceneTreeRow& row = state.treeRows[tree.keyExpandRow];

		if (row.type == SceneTreeRow::Type::Unit && row.unit)
			state.collapsedUnits.erase(row.unit->id);
		else if (row.type == SceneTreeRow::Type::Sprite && row.sprite)
			state.collapsedSprites.erase(row.sprite);

		hui::forceRepaint();
	}
}

void drawSpriteInspector(Editor::Impl& state, engine::Sprite* sprite)
{
	char unitName[64] = { 0 };
	snprintf(unitName, sizeof(unitName), "%s", sprite->unit && !sprite->unit->name.empty() ? sprite->unit->name.c_str() : "(none)");

	const char* name = sprite->name.empty() ? "(unnamed)" : sprite->name.c_str();
	const char* parentName = sprite->parent && !sprite->parent->name.empty() ? sprite->parent->name.c_str() : "(none)";

	hui::InspectorPropertyInfo objectProps[3] = {};
	objectProps[0].name = "Name";
	objectProps[0].type = hui::InspectorPropertyType::Label;
	objectProps[0].value = (void*)name;
	objectProps[1].name = "Parent";
	objectProps[1].type = hui::InspectorPropertyType::Label;
	objectProps[1].value = (void*)parentName;
	objectProps[2].name = "Unit";
	objectProps[2].type = hui::InspectorPropertyType::Label;
	objectProps[2].value = (void*)unitName;

	hui::InspectorPropertyInfo transformProps[4] = {};
	transformProps[0].name = "Position";
	transformProps[0].type = hui::InspectorPropertyType::Vec2;
	transformProps[0].value = &sprite->position.x;
	transformProps[0].scrollStep = 0.05f;
	transformProps[1].name = "Scale";
	transformProps[1].type = hui::InspectorPropertyType::Vec2;
	transformProps[1].value = &sprite->scale.x;
	transformProps[1].scrollStep = 0.01f;
	transformProps[2].name = "Pivot";
	transformProps[2].type = hui::InspectorPropertyType::Vec2;
	transformProps[2].value = &sprite->pivot.x;
	transformProps[2].scrollStep = 0.01f;
	transformProps[3].name = "Rotation";
	transformProps[3].type = hui::InspectorPropertyType::F32;
	transformProps[3].value = &sprite->rotation;
	transformProps[3].scrollStep = 0.5f;

	hui::InspectorPropertyInfo renderingProps[5] = {};
	renderingProps[0].name = "Visible";
	renderingProps[0].type = hui::InspectorPropertyType::Bool;
	renderingProps[0].value = &sprite->visible;
	renderingProps[1].name = "Collide";
	renderingProps[1].type = hui::InspectorPropertyType::Bool;
	renderingProps[1].value = &sprite->collide;
	renderingProps[2].name = "Shadow";
	renderingProps[2].type = hui::InspectorPropertyType::Bool;
	renderingProps[2].value = &sprite->shadow;
	renderingProps[3].name = "Vertical Flip";
	renderingProps[3].type = hui::InspectorPropertyType::Bool;
	renderingProps[3].value = &sprite->verticalFlip;
	renderingProps[4].name = "Horizontal Flip";
	renderingProps[4].type = hui::InspectorPropertyType::Bool;
	renderingProps[4].value = &sprite->horizontalFlip;

	hui::InspectorPropertyInfo combatProps[3] = {};
	combatProps[0].name = "Health";
	combatProps[0].type = hui::InspectorPropertyType::F32;
	combatProps[0].value = &sprite->health;
	combatProps[0].scrollStep = 0.5f;
	combatProps[1].name = "Max Health";
	combatProps[1].type = hui::InspectorPropertyType::F32;
	combatProps[1].value = &sprite->maxHealth;
	combatProps[1].scrollStep = 0.5f;
	combatProps[2].name = "Damage";
	combatProps[2].type = hui::InspectorPropertyType::F32;
	combatProps[2].value = &sprite->damage;
	combatProps[2].scrollStep = 0.1f;

	hui::InspectorGroup groups[4] = {};
	groups[0].name = nullptr;
	groups[0].properties = objectProps;
	groups[0].propertyCount = 3;
	groups[1].name = "Transform";
	groups[1].properties = transformProps;
	groups[1].propertyCount = 4;
	groups[2].name = "Rendering";
	groups[2].properties = renderingProps;
	groups[2].propertyCount = 5;
	groups[3].name = "Combat";
	groups[3].properties = combatProps;
	groups[3].propertyCount = 3;

	hui::InspectorParams params;
	params.id = "inspector";
	params.groups = groups;
	params.groupCount = 4;
	params.scrollOffset = &state.inspectorScroll;
	hui::inspector(params);
}

void drawUnitInspector(Editor::Impl& state, engine::Unit* unit)
{
	char idText[32] = { 0 };
	snprintf(idText, sizeof(idText), "%llu", (unsigned long long)unit->id);

	char typeText[128] = { 0 };
	snprintf(typeText, sizeof(typeText), "%s", unitTypeName(unit));
	const char* name = unit->name.empty() ? "(unnamed)" : unit->name.c_str();

	hui::InspectorPropertyInfo objectProps[5] = {};
	objectProps[0].name = "Name";
	objectProps[0].type = hui::InspectorPropertyType::Label;
	objectProps[0].value = (void*)name;
	objectProps[1].name = "Type";
	objectProps[1].type = hui::InspectorPropertyType::Label;
	objectProps[1].value = (void*)typeText;
	objectProps[2].name = "ID";
	objectProps[2].type = hui::InspectorPropertyType::Label;
	objectProps[2].value = (void*)idText;
	objectProps[3].name = "Layer";
	objectProps[3].type = hui::InspectorPropertyType::U32;
	objectProps[3].value = &unit->layerIndex;
	objectProps[4].name = "Visible";
	objectProps[4].type = hui::InspectorPropertyType::Bool;
	objectProps[4].value = &unit->visible;

	hui::InspectorPropertyInfo transformProps[3] = {};
	u32 transformPropCount = 0;

	if (unit->root)
	{
		transformProps[transformPropCount].name = "Position";
		transformProps[transformPropCount].type = hui::InspectorPropertyType::Vec2;
		transformProps[transformPropCount].value = &unit->root->position.x;
		transformProps[transformPropCount].scrollStep = 0.1f;
		transformPropCount++;

		transformProps[transformPropCount].name = "Scale";
		transformProps[transformPropCount].type = hui::InspectorPropertyType::Vec2;
		transformProps[transformPropCount].value = &unit->root->scale.x;
		transformProps[transformPropCount].scrollStep = 0.01f;
		transformPropCount++;

		transformProps[transformPropCount].name = "Rotation";
		transformProps[transformPropCount].type = hui::InspectorPropertyType::F32;
		transformProps[transformPropCount].value = &unit->root->rotation;
		transformProps[transformPropCount].scrollStep = 0.5f;
		transformPropCount++;
	}

	hui::InspectorPropertyInfo stateProps[6] = {};
	stateProps[0].name = "Speed";
	stateProps[0].type = hui::InspectorPropertyType::F32;
	stateProps[0].value = &unit->speed;
	stateProps[0].scrollStep = 0.1f;
	stateProps[1].name = "Age";
	stateProps[1].type = hui::InspectorPropertyType::F32;
	stateProps[1].value = &unit->age;
	stateProps[2].name = "Health";
	stateProps[2].type = hui::InspectorPropertyType::F32;
	stateProps[2].value = &unit->health;
	stateProps[2].scrollStep = 0.5f;
	stateProps[3].name = "Max Health";
	stateProps[3].type = hui::InspectorPropertyType::F32;
	stateProps[3].value = &unit->maxHealth;
	stateProps[3].scrollStep = 0.5f;
	stateProps[4].name = "Collide";
	stateProps[4].type = hui::InspectorPropertyType::Bool;
	stateProps[4].value = &unit->collide;
	stateProps[5].name = "Shadow";
	stateProps[5].type = hui::InspectorPropertyType::Bool;
	stateProps[5].value = &unit->shadow;

	hui::InspectorGroup groups[3] = {};
	groups[0].name = nullptr;
	groups[0].properties = objectProps;
	groups[0].propertyCount = 5;
	groups[1].name = "Transform";
	groups[1].properties = transformProps;
	groups[1].propertyCount = transformPropCount;
	groups[2].name = "State";
	groups[2].properties = stateProps;
	groups[2].propertyCount = 6;

	hui::InspectorParams params;
	params.id = "inspector";
	params.groups = groups;
	params.groupCount = transformPropCount ? 3 : 2;
	params.scrollOffset = &state.inspectorScroll;

	if (transformPropCount == 0)
	{
		groups[1].name = "State";
		groups[1].properties = stateProps;
		groups[1].propertyCount = 6;
	}

	hui::inspector(params);
}

void drawInspector(Editor::Impl& state)
{
	validateSelection(state);

	if (state.selectedSprite)
	{
		drawSpriteInspector(state, state.selectedSprite);
		return;
	}

	if (state.selectedUnit)
	{
		drawUnitInspector(state, state.selectedUnit);
		return;
	}

	hui::space();
	hui::label("No object selected", hui::HAlignType::Center);
	hui::labelCustomColor("Select an object in the Scene Tree to edit it.", themeLabelTextColor(), hui::HAlignType::Center);
}

void drawLogWindow(Editor::Impl& state)
{
	hui::Color infoColor = themeLabelTextColor();

	if (hui::button("Clear"))
		state.log.clear();

	hui::sameLine();

	if (hui::check("Auto scroll", &state.logAutoScroll) && state.logAutoScroll)
		state.logScroll.y = 1e9f;

	hui::line();

	f32 viewHeight = hui::layoutGetRemainingHeight();

	if (viewHeight < 40.0f)
		viewHeight = 40.0f;

	hui::scrollViewBegin("##logScroll", viewHeight, state.logScroll, hui::Point(0, 0),
		hui::ScrollViewFlags::NoBorder | hui::ScrollViewFlags::NoPadding | hui::ScrollViewFlags::NoHorizontalScroll);

	hui::Point contentStart = hui::widgetGetPosition();

	for (const LogLine& entry : state.log)
	{
		const char* typeName = "Info";
		hui::Color color = infoColor;

		if (entry.level == LogLine::Level::Warning)
		{
			typeName = "Warning";
			color = hui::Color::fromU8(240, 200, 90);
		}
		else if (entry.level == LogLine::Level::Error)
		{
			typeName = "Error";
			color = hui::Color::fromU8(240, 90, 90);
		}

		std::string text = std::string("[") + typeName + "] " + entry.text;
		hui::labelCustomColor(text.c_str(), color);
	}

	hui::Point contentEnd = hui::widgetGetPosition();
	hui::Point newScroll = hui::scrollViewEnd();

	f32 contentHeight = contentEnd.y - contentStart.y;
	f32 maxScroll = (std::max)(contentHeight - viewHeight, 0.0f);
	state.logAutoScroll = newScroll.y >= maxScroll - logAutoScrollSlope;
	state.logScroll = newScroll;
}

void drawMainMenu(Editor::Impl& state)
{
	state.showGame = hui::windowIsVisible("game");
	state.showSceneTree = hui::windowIsVisible("scene_tree");
	state.showInspector = hui::windowIsVisible("inspector");
	state.showLog = hui::windowIsVisible("log");

	if (!hui::menuBarBegin())
		return;

	if (hui::menuBegin("File"))
	{
		if (hui::menuItem("Reload Scripts", "F5"))
		{
			state.game->resourceLoader->reloadScripts();
			appendLog(state, LogLine::Level::Info, "Scripts reloaded");
		}

		if (hui::menuItem("Reload Sprites", "F6"))
		{
			state.game->resourceLoader->reloadSprites();
			appendLog(state, LogLine::Level::Info, "Sprites reloaded");
		}

		if (hui::menuItem("Reload Animations", "F7"))
		{
			state.game->resourceLoader->reloadAnimations();
			appendLog(state, LogLine::Level::Info, "Animations reloaded");
		}

		hui::menuSeparator();

		if (hui::menuItem("Exit Game", "Alt+F4"))
			state.game->exitGame = true;

		hui::menuEnd();
	}

	if (hui::menuBegin("Map"))
	{
		for (u32 i = 0; i < state.game->maps.size(); i++)
		{
			auto flags = (i32)i == state.game->currentMapIndex
				? hui::SelectableFlags::Checked
				: hui::SelectableFlags::Normal;

			if (hui::menuItem(state.game->maps[i].first.c_str(), "", 0, flags))
			{
				if (state.game->changeMapByIndex((i32)i))
				{
					state.selectedUnit = nullptr;
					state.selectedSprite = nullptr;
					appendLog(state, LogLine::Level::Info, "Loaded map: " + state.game->maps[i].first);
				}
			}
		}

		hui::menuEnd();
	}

	if (hui::menuBegin("View"))
	{
		auto toggle = [](bool& value, const char* windowId)
		{
			value = !value;
			hui::windowSetVisible(windowId, value);
		};

		if (hui::menuItem("Game", "", 0, state.showGame ? hui::SelectableFlags::Checked : hui::SelectableFlags::Normal))
			toggle(state.showGame, "game");

		if (hui::menuItem("Scene Tree", "", 0, state.showSceneTree ? hui::SelectableFlags::Checked : hui::SelectableFlags::Normal))
			toggle(state.showSceneTree, "scene_tree");

		if (hui::menuItem("Inspector", "", 0, state.showInspector ? hui::SelectableFlags::Checked : hui::SelectableFlags::Normal))
			toggle(state.showInspector, "inspector");

		if (hui::menuItem("Log", "", 0, state.showLog ? hui::SelectableFlags::Checked : hui::SelectableFlags::Normal))
			toggle(state.showLog, "log");

		hui::menuEnd();
	}

	if (hui::menuBegin("Help"))
	{
		if (hui::menuItem("About"))
			appendLog(state, LogLine::Level::Info, "Stellar Eagle editor - press F11 to toggle the overlay");

		hui::menuEnd();
	}

	hui::menuBarEnd();
}

void renderGameViewport(Editor::Impl& state)
{
	engine::Game* game = state.game;

	if (!game || !game->graphics)
		return;

	hui::Rect rc = state.gameViewportRect;
	int x = (int)floorf(rc.x);
	int y = (int)floorf(rc.y);
	int w = (int)ceilf(rc.width);
	int h = (int)ceilf(rc.height);

	if (w <= 0 || h <= 0)
		return;

	int windowHeight = (int)game->windowHeight;
	glEnable(GL_SCISSOR_TEST);
	glScissor(x, windowHeight - (y + h), w, h);
	glClearColor(0.055f, 0.057f, 0.065f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	f32 videoWidth = (f32)game->videoWidth;
	f32 videoHeight = (f32)game->videoHeight;
	f32 scale = (std::min)((f32)w / videoWidth, (f32)h / videoHeight);

	if (scale >= 1.0f)
		scale = floorf(scale);

	if (scale <= 0.0f)
		scale = 0.0001f;

	f32 newWidth = videoWidth * scale;
	f32 newHeight = videoHeight * scale;
	f32 posX = (f32)x + ((f32)w - newWidth) * 0.5f;
	f32 posY = (f32)y + ((f32)h - newHeight) * 0.5f;

	game->graphics->drawRenderTargetQuad(engine::Rect(roundf(posX), roundf(posY), roundf(newWidth), roundf(newHeight)));
	glDisable(GL_SCISSOR_TEST);
}

void gameViewportRenderCallback(hui::HNativeWindow wnd)
{
	if (!engine::Game::instance || !engine::Game::instance->editor)
		return;

	Editor::Impl* state = engine::Game::instance->editor->impl;

	if (state && state->enabled && state->initialized)
		renderGameViewport(*state);
}

void drawGameWindow(Editor::Impl& state)
{
	hui::windowSetNextFlags(hui::WindowFlags::Transparent | hui::WindowFlags::NoPadding);

	if (hui::windowBegin("game", "Game", nullptr, 0))
	{
		state.gameViewportRect = hui::viewportBegin("##gameViewport", 0);
		hui::renderCallbackAdd(gameViewportRenderCallback);
		hui::viewportEnd();
		hui::windowEnd();
	}
}

void drawFrame(Editor::Impl& state, bool lastEventInQueue)
{
	hui::frameBegin();
	hui::skipRenderingThisFrame(!lastEventInQueue);

	hui::windowSetNextFlags(hui::WindowFlags::NoTab | hui::WindowFlags::NoResize | hui::WindowFlags::NoPadding);
	hui::windowSetNextSize(0, state.menuBarHeight);

	if (hui::windowBegin("menu", "Main Menu", nullptr, 0))
	{
		drawMainMenu(state);
		hui::windowEnd();
	}

	if (hui::windowBegin("scene_tree", "Scene Tree", nullptr, 0))
	{
		drawSceneTree(state);
		hui::windowEnd();
	}

	drawGameWindow(state);

	if (hui::windowBegin("inspector", "Inspector", nullptr, 0))
	{
		drawInspector(state);
		hui::windowEnd();
	}

	if (hui::windowBegin("log", "Log", nullptr, 0))
	{
		drawLogWindow(state);
		hui::windowEnd();
	}

	hui::frameEnd();

	if (lastEventInQueue)
		hui::present();
}

bool initializeImpl(Editor::Impl& state)
{
	if (state.initialized)
		return true;

	if (!state.game || !state.game->window)
		return false;

	hui::Settings settings;
	settings.fpsThrottleEnable = false;
	settings.dockingStyle = hui::DockingGuidesStyle::InsideNativeWindows;
	settings.platformDesktopCoordinates = false;
	settings.dockAllowUndockingToNewNativeWindow = false;
	settings.dockNodeSpacing = 3.0f;
	settings.dockNodeResizeSplitterHitSize = 8.0f;
	state.settings = settings;

	Platform::initialize(state.settings.services, state.game->window);

	state.context = hui::contextCreate(state.settings);
	hui::contextSet(state.context);
	state.mainWindow = Platform::mainWindow();

	if (!state.mainWindow)
	{
		LOG_ERROR("Editor cannot create its main window");
		hui::contextDestroy(state.context);
		state.context = nullptr;
		Platform::shutdown(state.settings.services);
		return false;
	}

	hui::DockNodeId root = hui::dockNodeCreateRoot(state.mainWindow);
	buildDefaultLayout(root);

	std::string themePath = state.game->dataRoot + defaultThemeRelativePath;
	char err[2048] = { 0 };
	hui::HTheme theme = hui::loadThemeFromJson(themePath.c_str(), err, sizeof(err));

	if (!theme)
		theme = hui::createBuiltinTheme(state.settings.defaultAtlasSize);

	if (!theme)
	{
		LOG_ERROR("Editor cannot create a theme");
		hui::contextDestroy(state.context);
		state.context = nullptr;
		Platform::shutdown(state.settings.services);
		return false;
	}

	state.theme = theme;
	hui::themeSet(theme);
	hui::themeBuild(theme);

	hui::ImageData atlas = hui::themeGetAtlasImageData();
	state.atlasTexture = createGpuTexture(atlas);
	hui::themeSetAtlasTexture(getGpuTextureHandle(state.atlasTexture));

	hui::WidgetElementInfo menuBarInfo;
	hui::themeGetWidgetElementInfo(hui::WidgetElementId::MenuBarBody, hui::WidgetStateType::Normal, menuBarInfo);
	state.menuBarHeight = menuBarInfo.height;

	state.initialized = true;

	appendLog(state, LogLine::Level::Info, "Editor started");
	appendLog(state, LogLine::Level::Info, "F11 toggles the editor overlay");

	if (state.game->map)
		appendLog(state, LogLine::Level::Info, "Map: " + state.game->map->path);

	appendLog(state, LogLine::Level::Info, "Units: " + std::to_string(state.game->units.size()));

	return true;
}
}

Editor::Editor(engine::Game* game)
{
	impl = new Impl();
	impl->game = game;
}

Editor::~Editor()
{
	shutdown();
	delete impl;
	impl = nullptr;
}

void Editor::toggle()
{
	if (!impl)
		return;

	if (!impl->initialized && !initializeImpl(*impl))
		return;

	impl->enabled = !impl->enabled;
	Platform::setActive(impl->enabled);

	if (impl->enabled)
	{
		hui::forceRepaint();
		appendLog(*impl, LogLine::Level::Info, "Editor enabled");
	}
}

bool Editor::isEnabled() const
{
	return impl && impl->enabled;
}

void Editor::render()
{
	if (!impl || !impl->initialized || !impl->enabled)
		return;

	Impl& state = *impl;

	HUI_SERVICES.setCurrentWindow(state.mainWindow);
	HUI_SERVICES.clearBackbuffer({ 0.10f, 0.10f, 0.12f, 1.0f });
	hui::contextGetSettings().deltaTime = state.game->realDeltaTime;
	hui::contextUpdate();

	auto eventCount = hui::inputEventGetCount();

	if (eventCount)
	{
		for (size_t i = 0; i < eventCount; i++)
		{
			hui::InputEvent ev = hui::inputEventGetAtIndex(i);
			hui::inputEventSet(ev);
			drawFrame(state, i == eventCount - 1);
		}
	}
	else
	{
		drawFrame(state, true);
	}
}

void Editor::shutdown()
{
	if (!impl || !impl->initialized)
		return;

	impl->enabled = false;
	Platform::setActive(false);

	if (impl->atlasTexture)
	{
		destroyGpuTexture(impl->atlasTexture);
		impl->atlasTexture = nullptr;
	}

	if (impl->context)
	{
		hui::contextDestroy(impl->context);
		impl->context = nullptr;
	}

	Platform::shutdown(impl->settings.services);

	impl->theme = nullptr;
	impl->mainWindow = nullptr;
	impl->initialized = false;
}
}
