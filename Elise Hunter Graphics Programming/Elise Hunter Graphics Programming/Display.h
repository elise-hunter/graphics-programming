#pragma once
#include <SDL\SDL.h>
#include <GL\glew.h>
#include <string>

class Display
{
public:
	Display();
	~Display();
	void initDisplay();
	void swapBuffer();
	void clearDisplay(float r, float g, float b, float a);

	float getWidth();
	float getHeight();

private:
	[[noreturn]] void returnError(const std::string& errorString);

	SDL_GLContext glContext;
	SDL_Window* sdlWindow;
	float screenWidth;
	float screenHeight;
};
