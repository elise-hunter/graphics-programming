#pragma once
#include <SDL\SDL.h>
#include <GL\glew.h>
#include <string>
#include <glm\glm.hpp>
#include "Display.h"
#include "Shader.h"
#include "Camera.h"
#include "Mesh.h"
#include "Texture.h"
#include "LampGeometry.h"
#include "SkyBox.h"
#include "LampController.h"
#include "GpuTimers.h"

// The coursework scene: a lava lamp on a table in a room.
// Shader 1: shaderGeoText.geom - the lamp breaks apart and rebuilds (space)
// Shader 2: lamp_metal.frag - environment mapped cap; the glass in lamp_glass.frag
// Shader 3: lamp_glass.frag - raymarched wax inside the bottle
class LavaLamp
{
public:
	LavaLamp();
	~LavaLamp();

	void run();

private:
	// the lights a frame (or a cubemap face) is drawn with
	struct Lighting
	{
		glm::vec3 lightPos;
		glm::vec3 lightColour;
		glm::vec3 ambient;
		glm::vec3 moonColour;
		glm::vec3 poolCentre; // the lamp's pool of light on the table
		glm::vec3 poolColour;
	};

	void init();
	void loadShaders();
	void captureRoomCubemaps();
	void captureCubemap(GLuint cubemap, const glm::vec3& eye, const Lighting& lighting);

	void processInput();
	void update(float dt);
	void render();
	void drawRoom(const Lighting& lighting, bool toneMap, const glm::mat4& view, const glm::mat4& projection);
	void drawLamp(const Lighting& lighting, bool timed);
	void setLighting(Shader& shader, const Lighting& lighting);
	void uploadCamera(const CameraData& data);
	Lighting liveLighting() const;
	void placeCamera();
	void printHelp() const;
	void printTimings(const char* label);

	// GPU time per pass: T prints it every second
	enum TimerSection { TIME_ROOM, TIME_METAL, TIME_GLASS, TIME_SECTIONS };
	GpuTimers timers;
	bool showTimings;
	double cpuFrameMsTotal; // wall-clock frame time, averaged alongside the GPU times
	float timingClock; // seconds since the last printed line

	bool blobCulling; // B, sent to lamp_glass.frag

	Display display;
	bool running;

	LampController lamp;
	BottleShape bottle;

	Shader roomShader; // scene.vert + room.frag
	Shader metalShader; // lamp.vert + shaderGeoText.geom + lamp_metal.frag (base and cap)
	Shader glassShader; // lamp.vert + shaderGeoText.geom + lamp_glass.frag

	Skybox sky; // the Week 9 lab's skybox, seen through the window
	Mesh roomMesh, tableMesh;
	Mesh baseMesh, glassMesh, capMesh;
	Texture metalTexture, smudgeTexture;

	GLuint cameraUBO;
	GLuint cubeOn, cubeOff; // the room with the lamp on and off, captured at start-up

	// orbit camera: yaw, pitch and distance place the Camera around the lamp
	Camera camera;
	float yaw, pitch, distance;
	bool dragging;

	float time;
	Uint64 lastCounter;
};
