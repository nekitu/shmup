#pragma once

namespace engine
{
struct Game;
}

namespace editor
{
struct Editor
{
	struct Impl;

	Impl* impl = nullptr;

	explicit Editor(engine::Game* game);
	~Editor();

	void toggle();
	void render();
	void shutdown();
	bool isEnabled() const;
};
}
