#include "engine/types.h"
#include "engine/game.h"

int main(int argc, char** args)
{
	engine::Game game;

	game.loadConfig();

	if (!game.initialize())
	{
		return 1;
	}

	game.mainLoop();
	game.shutdown();

	return 0;
}
