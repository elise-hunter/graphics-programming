#pragma once
#include <SDL\SDL.h>
#include <GL\glew.h>
#include <vector>
#include "Display.h"
#include "Shader.h"
#include "Camera.h"
#include "Mesh.h"
#include "SkyBox.h"
#include "GpuTimers.h"

enum class GameState { PLAY, EXIT };

// Week 9: who builds the matrices. Keys 1 and 2 switch at run time.
enum class DrawMode
{
	CPU_UPDATE = 1, // the Week 8 baseline: the CPU builds the matrices, SubData uploads them
	COMPUTE_MOVE = 2 // a compute shader moves the objects and builds their matrices. The GPU owns the state
};

class MainGame
{
public:
	MainGame();
	~MainGame();

	void run();

private:
	void initSystems();
	float gridExtent();
	void placeCamera();
	void setMode(DrawMode newMode);
	int gridSide();
	void layoutGrid();
	void initGpuBuffers();
	void processInput();
	void gameLoop();
	void drawGame();

	void updateCameraBuffer();
	void updateTransforms(); // mode 1
	void uploadTransforms(); // mode 1
	void dispatchMove(); // mode 2
	void drawInstanced();

	void initTerrain(); // extension: height map texture and flat grid, made once
	void dispatchTerrain(); // terrain.comp fills the height map
	void drawTerrain(); // terrain.vert lifts the grid

	// frustum culling (C), the frozen frustum (F) and the fly camera that shows it off
	void updateFlyCamera();
	void updateFrustum();
	bool sphereInFrustum(const glm::vec3& centre, float radius) const;

	void recordFrameTime();

	Display _gameDisplay;
	GameState _gameState;
	Mesh mesh1; // ball
	Camera myCamera;
	Shader instancedShader; // instanced.vert: model[gl_InstanceID] from the SSBO
	Shader moveShader; // move.comp
	Skybox skybox;

	// extension: terrain from a compute shader
	Shader terrainCompShader; // terrain.comp
	Shader terrainDrawShader; // terrain.vert and object.frag
	Mesh terrainMesh; // the flat grid
	GLuint heightTexture; // R32F: written by terrain.comp, sampled by terrain.vert
	GLint terrainTimeLoc;
	bool terrainOn; // t key

	DrawMode mode;
	int objectCount;

	// vec4 not vec3: std430 pads a vec3 array to 16 bytes a row
	std::vector<glm::vec4> positions;
	std::vector<glm::vec4> velocities;
	std::vector<glm::mat4> transforms; // mode 1 only

	// the move.comp uniform locations, looked up once
	GLint moveTimeLoc, moveDtLoc, moveCountLoc, moveHalfSideLoc, moveBoxHeightLoc;
	GLint moveCullOnLoc, movePlanesLoc, moveCullRadiusLoc;

	// frustum culling
	bool cullOn;
	bool frustumFrozen; // keep culling against where the camera was, to see what is dropped
	glm::vec4 frustumPlanes[6]; // inward normal in xyz, offset in w: inside when dot(n, p) + w >= 0
	GLuint indirectBuffer; // the draw command for mode 2; move.comp writes its instance count
	unsigned int visibleCount; // mode 1: counted on the CPU. Mode 2: read back once per timing line

	// fly camera
	glm::vec3 camPos;
	float camYaw, camPitch;
	bool dragging;

	GLuint cameraUBO; // binding 0
	GLuint modelSSBO; // binding 2, mat4 per object
	GLuint positionSSBO; // binding 3, vec4 per object
	GLuint velocitySSBO; // binding 4, vec4 per object

	// timing: CPU update, CPU submit and frame here; GPU compute and draw in timers
	enum TimerSection { TIME_COMPUTE, TIME_DRAW, TIME_SECTIONS };
	GpuTimers timers;
	Uint64 frameStart;
	double updateMsTotal, submitMsTotal, frameMsTotal;
	int framesTimed;

	float counter; // seconds since start
	float deltaSeconds; // last frame length, the dt for move.comp
};
