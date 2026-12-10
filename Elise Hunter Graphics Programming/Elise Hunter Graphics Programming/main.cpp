#include "MainGame.h"
#include "LavaLamp.h"

// Pick what to launch by changing LAUNCH below, then rebuild:
// Launch::LavaLamp - the lava lamp i.e. my coursework (default)
// Launch::Week9 - the Week 9 compute shader lab
enum class Launch { LavaLamp, Week9 };
constexpr Launch LAUNCH = Launch::LavaLamp;

int main(int argc, char** argv) //argument used to call SDL main
{
	if (LAUNCH == Launch::Week9)
	{
		MainGame mainGame;
		mainGame.run();
	}
	else
	{
		LavaLamp game;
		game.run();
	}
	return 0;
}
