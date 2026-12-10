#include "Display.h"
#include <iostream>
#include <cstdlib>

Display::Display()
{
	sdlWindow = nullptr;
	glContext = nullptr;
	screenWidth = 1920.0f;
	screenHeight = 1024.0f;
}

// the reverse of initDisplay: context first, then the window
Display::~Display()
{
	SDL_GL_DeleteContext(glContext);
	SDL_DestroyWindow(sdlWindow);
	SDL_Quit();
}

float Display::getWidth() { return screenWidth; }
float Display::getHeight() { return screenHeight; }

// fatal: nothing after initDisplay can run without a window and a context
void Display::returnError(const std::string& errorString)
{
	std::cerr << errorString << ": " << SDL_GetError() << std::endl;
	std::cerr << "press enter to quit...";
	std::cin.get();
	SDL_Quit();
	std::exit(EXIT_FAILURE);
}

void Display::swapBuffer()
{
	SDL_GL_SwapWindow(sdlWindow);
}

void Display::clearDisplay(float r, float g, float b, float a)
{
	glClearColor(r, g, b, a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Display::initDisplay()
{
	SDL_Init(SDL_INIT_EVERYTHING);

	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);     // minimum bits per colour channel
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);  // z-buffer
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

	// Task 0: DSA calls need OpenGL 4.5. Ask for it, or the driver picks.
	// Compatibility profile so the skybox and old shaders keep working.
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);

	sdlWindow = SDL_CreateWindow("Game Window", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)screenWidth, (int)screenHeight, SDL_WINDOW_OPENGL);

	if (sdlWindow == nullptr)
	{
		returnError("window failed to create");
	}

	glContext = SDL_GL_CreateContext(sdlWindow);

	if (glContext == nullptr)
	{
		returnError("SDL_GL context failed to create");
	}

	GLenum error = glewInit();
	if (error != GLEW_OK)
	{
		returnError("GLEW failed to initialise");
	}

	SDL_GL_SetSwapInterval(0); // task 5: no vsync, or every frame reads as 1/refresh rate
	std::cout << "OpenGL " << glGetString(GL_VERSION) << std::endl;

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);   // skip faces pointing away from the camera
}
