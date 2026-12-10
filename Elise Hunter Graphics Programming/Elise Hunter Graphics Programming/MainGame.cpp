#include "MainGame.h"
#include <iostream>
#include <cmath>
#include <cstddef>
#include <algorithm>

static const int START_OBJECT_COUNT = 10000;
static const int MIN_OBJECT_COUNT = 100;
static const int MAX_OBJECT_COUNT = 1000000; // immutable storage cannot grow, so allocate the ceiling
static const float GRID_SPACING = 2.0f;
static const float OBJECT_SCALE = 0.6f; // same 0.6 in move.comp
static const int FRAMES_PER_TIMING_PRINT = 60;

static const GLuint CAMERA_BINDING = 0;
static const GLuint MODEL_BINDING = 2;
static const GLuint POSITION_BINDING = 3; // "binding = 3" in move.comp
static const GLuint VELOCITY_BINDING = 4; // "binding = 4" in move.comp
static const GLuint DRAW_COMMAND_BINDING = 6; // "binding = 6" in move.comp

// frustum culling: Ball.obj reaches 1.0031 from its centre, times the object scale
static const float CULL_RADIUS = OBJECT_SCALE * 1.0032f;

// the fly camera, to go in among the objects and see culling at work
static const float FLY_SPEED_PER_EXTENT = 0.25f; // grid widths per second
static const float FAST_FLY = 4.0f; // shift held
static const float TURN_SPEED = 1.2f; // radians per second, Q and E
static const float MOUSE_LOOK = 0.004f; // radians per pixel dragged

// glDrawElementsIndirect's command, the layout the GL spec fixes
struct DrawElementsIndirectCommand
{
	GLuint count; // indices per instance
	GLuint instanceCount; // move.comp adds to this
	GLuint firstIndex;
	GLint baseVertex;
	GLuint baseInstance;
};

static const int LOCAL_SIZE = 64; // invocations per workgroup, local_size_x in move.comp

// the box the objects bounce in: x and z within +-halfSide, y from 0 to BOX_HEIGHT
static const float BOX_HEIGHT = 40.0f;
static const float MIN_SPEED = 2.0f;
static const float MAX_SPEED = 6.0f;

// small LCG so every run starts the same
static const unsigned int RANDOM_SEED = 12345u;
static const unsigned int LCG_MULTIPLIER = 1664525u;
static const unsigned int LCG_INCREMENT = 1013904223u;

// camera backs off with the grid. 200 units gives the Week 8 position (0, 70, -150)
static const float MIN_CAMERA_EXTENT = 200.0f;
static const float CAMERA_HEIGHT_PER_EXTENT = 0.35f;
static const float CAMERA_BACK_PER_EXTENT = 0.75f;
static const float CAMERA_FOV = 70.0f;
static const float CAMERA_FAR = 5000.0f;

// extension: terrain
static const int TERRAIN_TEXTURE_SIZE = 512; // height map pixels per side
static const int TERRAIN_LOCAL_SIZE = 16; // local_size_x and local_size_y in terrain.comp
static const int TERRAIN_GRID = 256; // grid vertices per side
static const float TERRAIN_SIZE = 400.0f; // world units per side. Same number in terrain.vert
static const GLuint HEIGHT_IMAGE_UNIT = 0; // "binding = 0" in terrain.comp
static const GLuint HEIGHT_TEXTURE_UNIT = 1; // "binding = 1" in terrain.vert

// 0 up to just under 1. Top 24 bits, the low bits of an LCG are poor.
static float nextRandom01(unsigned int& state)
{
	state = state * LCG_MULTIPLIER + LCG_INCREMENT;
	return (float)(state >> 8) / 16777216.0f;
}

static float nextVelocityComponent(unsigned int& state)
{
	float speed = MIN_SPEED + (MAX_SPEED - MIN_SPEED) * nextRandom01(state);
	if (nextRandom01(state) < 0.5f)
		speed = -speed;
	return speed;
}

MainGame::MainGame()
{
	_gameState = GameState::PLAY;
	mode = DrawMode::CPU_UPDATE;
	objectCount = START_OBJECT_COUNT;
	moveTimeLoc = moveDtLoc = moveCountLoc = moveHalfSideLoc = moveBoxHeightLoc = -1;
	cameraUBO = 0;
	modelSSBO = 0;
	positionSSBO = 0;
	velocitySSBO = 0;
	frameStart = 0;
	updateMsTotal = submitMsTotal = frameMsTotal = 0.0;
	framesTimed = 0;
	counter = 0.0f;
	deltaSeconds = 0.0f;
	heightTexture = 0;
	terrainTimeLoc = -1;
	terrainOn = false;
	moveCullOnLoc = movePlanesLoc = moveCullRadiusLoc = -1;
	cullOn = true;
	frustumFrozen = false;
	for (glm::vec4& plane : frustumPlanes)
		plane = glm::vec4(0.0f);
	indirectBuffer = 0;
	visibleCount = 0;
	camPos = glm::vec3(0.0f);
	camYaw = camPitch = 0.0f;
	dragging = false;
}

MainGame::~MainGame()
{
	glDeleteTextures(1, &heightTexture);
	glDeleteBuffers(1, &indirectBuffer);
	glDeleteBuffers(1, &velocitySSBO);
	glDeleteBuffers(1, &positionSSBO);
	glDeleteBuffers(1, &modelSSBO);
	glDeleteBuffers(1, &cameraUBO);
}

void MainGame::run()
{
	initSystems();
	gameLoop();
}

void MainGame::initSystems()
{
	_gameDisplay.initDisplay();

	mesh1.loadModel("..\\res\\Ball.obj");
	instancedShader.init("..\\res\\instanced.vert", "..\\res\\object.frag");

	moveShader.initCompute("..\\res\\move.comp");
	moveTimeLoc = glGetUniformLocation(moveShader.getID(), "time");
	moveDtLoc = glGetUniformLocation(moveShader.getID(), "dt");
	moveCountLoc = glGetUniformLocation(moveShader.getID(), "objectCount");
	moveHalfSideLoc = glGetUniformLocation(moveShader.getID(), "halfSide");
	moveBoxHeightLoc = glGetUniformLocation(moveShader.getID(), "boxHeight");
	moveCullOnLoc = glGetUniformLocation(moveShader.getID(), "cullOn");
	movePlanesLoc = glGetUniformLocation(moveShader.getID(), "frustumPlanes");
	moveCullRadiusLoc = glGetUniformLocation(moveShader.getID(), "cullRadius");

	terrainCompShader.initCompute("..\\res\\terrain.comp");
	terrainTimeLoc = glGetUniformLocation(terrainCompShader.getID(), "time");
	terrainDrawShader.init("..\\res\\terrain.vert", "..\\res\\object.frag");

	skybox.init(Skybox::facesIn("..\\res\\skybox\\"));

	initGpuBuffers(); // before layoutGrid, which uploads into them
	layoutGrid();
	placeCamera();

#ifndef NDEBUG
	std::cout << "Debug build: timings are slow, measure in Release.\n";
#endif
	std::cout << "1 CPU update | 2 compute update | T terrain | C culling | F freeze frustum\n"
		<< "Up/Down object count x10 or /10 (" << MIN_OBJECT_COUNT << "-" << MAX_OBJECT_COUNT << ", now " << objectCount << ")\n"
		<< "WASD fly | Q/E or left-drag turn | Shift faster | R reset camera\n";
}

// the grid's width in world units, never less than MIN_CAMERA_EXTENT
float MainGame::gridExtent()
{
	float extent = gridSide() * GRID_SPACING;
	if (extent < MIN_CAMERA_EXTENT)
		extent = MIN_CAMERA_EXTENT;
	return extent;
}

// back to the overview: behind the grid, looking at its centre
void MainGame::placeCamera()
{
	float extent = gridExtent();
	camPos = glm::vec3(0.0f, extent * CAMERA_HEIGHT_PER_EXTENT, -extent * CAMERA_BACK_PER_EXTENT);
	const glm::vec3 toCentre = glm::normalize(-camPos);
	camYaw = std::atan2(toCentre.x, toCentre.z);
	camPitch = std::asin(toCentre.y);
	myCamera.initCamera(camPos, CAMERA_FOV, (float)_gameDisplay.getWidth() / _gameDisplay.getHeight(), 0.1f, CAMERA_FAR);
	myCamera.setLook(glm::vec3(0.0f, 0.0f, 0.0f));
}

// WASD along where the camera looks, Q E to turn; mouse dragging turns too (processInput)
void MainGame::updateFlyCamera()
{
	const Uint8* keys = SDL_GetKeyboardState(nullptr);
	const float dt = std::min(deltaSeconds, 0.1f);
	if (keys[SDL_SCANCODE_Q]) camYaw += TURN_SPEED * dt;
	if (keys[SDL_SCANCODE_E]) camYaw -= TURN_SPEED * dt;
	camPitch = std::min(std::max(camPitch, -1.5f), 1.5f);

	const glm::vec3 forward(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch));
	const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
	glm::vec3 move(0.0f);
	if (keys[SDL_SCANCODE_W]) move += forward;
	if (keys[SDL_SCANCODE_S]) move -= forward;
	if (keys[SDL_SCANCODE_D]) move += right;
	if (keys[SDL_SCANCODE_A]) move -= right;
	float speed = gridExtent() * FLY_SPEED_PER_EXTENT;
	if (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT])
		speed *= FAST_FLY;
	camPos += move * speed * dt;

	myCamera.setPos(camPos);
	myCamera.setLook(camPos + forward);
}

// The six planes of the view volume, straight from projection * view (Gribb and
// Hartmann's method). A point p is inside the frustum when, for row r of the
// matrix, -w <= x, y, z <= w in clip space; each of those six inequalities is a
// plane (row3 +- row0, row3 +- row1, row3 +- row2) in world space. Normalised, so
// dot(n, p) + d is a true distance and the sphere test can compare it to a radius.
void MainGame::updateFrustum()
{
	if (frustumFrozen)
		return; // keep culling against the frozen camera
	const glm::mat4 m = myCamera.getProjection() * myCamera.getView();
	const glm::vec4 row0(m[0][0], m[1][0], m[2][0], m[3][0]); // glm is column-major: m[column][row]
	const glm::vec4 row1(m[0][1], m[1][1], m[2][1], m[3][1]);
	const glm::vec4 row2(m[0][2], m[1][2], m[2][2], m[3][2]);
	const glm::vec4 row3(m[0][3], m[1][3], m[2][3], m[3][3]);
	frustumPlanes[0] = row3 + row0; // left
	frustumPlanes[1] = row3 - row0; // right
	frustumPlanes[2] = row3 + row1; // bottom
	frustumPlanes[3] = row3 - row1; // top
	frustumPlanes[4] = row3 + row2; // near
	frustumPlanes[5] = row3 - row2; // far
	for (glm::vec4& plane : frustumPlanes)
		plane /= glm::length(glm::vec3(plane));
}

// the same test move.comp makes, for mode 1
bool MainGame::sphereInFrustum(const glm::vec3& centre, float radius) const
{
	for (const glm::vec4& plane : frustumPlanes)
	{
		if (glm::dot(glm::vec3(plane), centre) + plane.w < -radius)
			return false;
	}
	return true;
}

// mode 2 moves the positions on the GPU, so a mode change starts the grid again
void MainGame::setMode(DrawMode newMode)
{
	mode = newMode;
	layoutGrid();
}

int MainGame::gridSide()
{
	return (int)ceilf(sqrtf((float)objectCount));
}

// Square grid on the XZ plane, centred on the origin. 10,000 objects is 100 x 100.
// The only upload of positions and velocities. After this the compute shader owns them.
void MainGame::layoutGrid()
{
	// mode 2 starts at random heights so the balls are not all on the floor
	const bool scatterHeight = (mode != DrawMode::CPU_UPDATE);
	const int side = gridSide();
	unsigned int randomState = RANDOM_SEED;
	for (int i = 0; i < objectCount; i++)
	{
		int x = i % side - side / 2;
		int z = i / side - side / 2;
		float y = 0.0f;
		if (scatterHeight)
			y = nextRandom01(randomState) * BOX_HEIGHT;
		positions[i] = glm::vec4(x * GRID_SPACING, y, z * GRID_SPACING, 0.0f);

		float vx = nextVelocityComponent(randomState);
		float vy = nextVelocityComponent(randomState);
		float vz = nextVelocityComponent(randomState);
		velocities[i] = glm::vec4(vx, vy, vz, 0.0f);
	}

	glNamedBufferSubData(positionSSBO, 0, objectCount * sizeof(glm::vec4), positions.data());
	glNamedBufferSubData(velocitySSBO, 0, objectCount * sizeof(glm::vec4), velocities.data());
}

void MainGame::initGpuBuffers()
{
	// Week 7: camera UBO, SubData every frame
	glCreateBuffers(1, &cameraUBO);
	glNamedBufferStorage(cameraUBO, sizeof(CameraData), nullptr, GL_DYNAMIC_STORAGE_BIT);
	glBindBufferBase(GL_UNIFORM_BUFFER, CAMERA_BINDING, cameraUBO);

	// Week 8: one matrix per object. Mode 1 fills it with SubData, mode 2 with compute.
	glCreateBuffers(1, &modelSSBO);
	glNamedBufferStorage(modelSSBO, MAX_OBJECT_COUNT * sizeof(glm::mat4), nullptr, GL_DYNAMIC_STORAGE_BIT);

	glCreateBuffers(1, &positionSSBO);
	glNamedBufferStorage(positionSSBO, MAX_OBJECT_COUNT * sizeof(glm::vec4), nullptr, GL_DYNAMIC_STORAGE_BIT);
	glCreateBuffers(1, &velocitySSBO);
	glNamedBufferStorage(velocitySSBO, MAX_OBJECT_COUNT * sizeof(glm::vec4), nullptr, GL_DYNAMIC_STORAGE_BIT);

	// frustum culling in mode 2: one draw command, its instance count filled in by move.comp
	glCreateBuffers(1, &indirectBuffer);
	glNamedBufferStorage(indirectBuffer, sizeof(DrawElementsIndirectCommand), nullptr, GL_DYNAMIC_STORAGE_BIT);

	// CPU copies sized to the same ceiling, once, so changing the count never reallocates
	positions.resize(MAX_OBJECT_COUNT);
	velocities.resize(MAX_OBJECT_COUNT);
	transforms.resize(MAX_OBJECT_COUNT);

	timers.init(TIME_SECTIONS);   // compute then draw, each read a frame late

	initTerrain();
}

// Extension. The height map is one float per pixel that never leaves the GPU.
// The grid is flat: the CPU never sets a height, terrain.vert reads it from the map.
void MainGame::initTerrain()
{
	glCreateTextures(GL_TEXTURE_2D, 1, &heightTexture);
	glTextureStorage2D(heightTexture, 1, GL_R32F, TERRAIN_TEXTURE_SIZE, TERRAIN_TEXTURE_SIZE);
	glTextureParameteri(heightTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST); // terrain.vert uses texelFetch
	glTextureParameteri(heightTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	std::vector<Vertex> vertices(TERRAIN_GRID * TERRAIN_GRID);
	for (int j = 0; j < TERRAIN_GRID; j++)
	{
		for (int i = 0; i < TERRAIN_GRID; i++)
		{
			const float u = (float)i / (TERRAIN_GRID - 1);
			const float v = (float)j / (TERRAIN_GRID - 1);
			Vertex& vertex = vertices[j * TERRAIN_GRID + i];
			vertex.position = glm::vec3((u - 0.5f) * TERRAIN_SIZE, 0.0f, (v - 0.5f) * TERRAIN_SIZE);
			vertex.texCoord = glm::vec2(u, v);
			vertex.normal = glm::vec3(0.0f, 1.0f, 0.0f); // terrain.vert works the real one out
		}
	}

	// two triangles per cell, counter-clockwise seen from above, or culling removes the top
	std::vector<unsigned int> indices;
	indices.reserve((TERRAIN_GRID - 1) * (TERRAIN_GRID - 1) * 6);
	for (int j = 0; j < TERRAIN_GRID - 1; j++)
	{
		for (int i = 0; i < TERRAIN_GRID - 1; i++)
		{
			const unsigned int a = j * TERRAIN_GRID + i;
			const unsigned int b = a + TERRAIN_GRID;   // one row on
			indices.push_back(a);
			indices.push_back(b);
			indices.push_back(a + 1);
			indices.push_back(a + 1);
			indices.push_back(b);
			indices.push_back(b + 1);
		}
	}
	terrainMesh.init(vertices.data(), (unsigned int)vertices.size(), indices.data(), (unsigned int)indices.size());
}

void MainGame::dispatchTerrain()
{
	glBindImageTexture(HEIGHT_IMAGE_UNIT, heightTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
	terrainCompShader.Bind();
	glUniform1f(terrainTimeLoc, counter);

	// round up in x and y. 512 / 16 divides exactly, another size may not
	const GLuint groups = (GLuint)((TERRAIN_TEXTURE_SIZE + TERRAIN_LOCAL_SIZE - 1) / TERRAIN_LOCAL_SIZE);
	glDispatchCompute(groups, groups, 1);

	// the reader is a texture fetch in terrain.vert, so that is the bit
	glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
}

void MainGame::drawTerrain()
{
	glBindTextureUnit(HEIGHT_TEXTURE_UNIT, heightTexture);
	terrainDrawShader.Bind();
	terrainMesh.draw();
}

void MainGame::updateCameraBuffer()
{
	const CameraData cd = myCamera.getBufferData();
	glNamedBufferSubData(cameraUBO, 0, sizeof(cd), &cd);
}

// mode 1: the Week 8 loop. This is the update column.
void MainGame::updateTransforms()
{
	const glm::vec3 up(0.0f, 1.0f, 0.0f);
	const glm::vec3 scale(OBJECT_SCALE);
	// with culling, only the objects in view get a matrix, packed at the front:
	// less to build, less to upload and less to draw
	unsigned int count = 0;
	for (int i = 0; i < objectCount; i++)
	{
		if (cullOn && !sphereInFrustum(glm::vec3(positions[i]), CULL_RADIUS))
			continue;
		transforms[count++] = glm::translate(glm::vec3(positions[i])) * glm::rotate(counter + i * 0.01f, up) * glm::scale(scale);
	}
	visibleCount = count;
}

void MainGame::uploadTransforms()
{
	glNamedBufferSubData(modelSSBO, 0, visibleCount * sizeof(glm::mat4), transforms.data());
}

// mode 2: move.comp owns positions and velocities and writes the matrices
void MainGame::dispatchMove()
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, POSITION_BINDING, positionSSBO); // read and written
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, VELOCITY_BINDING, velocitySSBO); // read and written
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, MODEL_BINDING, modelSSBO); // written

	// The draw command, reset each frame. With culling the shader counts the visible
	// objects up from 0; without, every object is drawn.
	const DrawElementsIndirectCommand command = { mesh1.indexCount(), cullOn ? 0u : (GLuint)objectCount, 0, 0, 0 };
	glNamedBufferSubData(indirectBuffer, 0, sizeof(command), &command);
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, DRAW_COMMAND_BINDING, indirectBuffer); // instanceCount written

	// the grid is side objects wide at GRID_SPACING each, centred on the origin
	const float halfSide = gridSide() * GRID_SPACING / 2.0f;

	moveShader.Bind();
	glUniform1f(moveTimeLoc, counter);
	glUniform1f(moveDtLoc, deltaSeconds);
	glUniform1ui(moveCountLoc, (GLuint)objectCount);
	glUniform1f(moveHalfSideLoc, halfSide);
	glUniform1f(moveBoxHeightLoc, BOX_HEIGHT);
	glUniform1i(moveCullOnLoc, cullOn ? 1 : 0);
	glUniform4fv(movePlanesLoc, 6, &frustumPlanes[0][0]);
	glUniform1f(moveCullRadiusLoc, CULL_RADIUS);

	// round up: 10,000 / 64 is 157 groups. The shader skips the spare threads.
	const GLuint groups = (GLuint)((objectCount + LOCAL_SIZE - 1) / LOCAL_SIZE);
	glDispatchCompute(groups, 1, 1);

	// the vertex shader reads the matrices move.comp wrote, and the draw reads the
	// instance count it wrote into the command: that read is the command barrier
	glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT);
}

void MainGame::drawInstanced()
{
	glBindBufferBase(GL_SHADER_STORAGE_BUFFER, MODEL_BINDING, modelSSBO);
	instancedShader.Bind();
	if (mode == DrawMode::COMPUTE_MOVE)
		mesh1.drawIndirect(indirectBuffer);   // as many as move.comp found in view
	else
		mesh1.drawInstanced(visibleCount);
}

static double msBetween(Uint64 from, Uint64 to)
{
	return (to - from) * 1000.0 / SDL_GetPerformanceFrequency();
}

static double msSince(Uint64 then)
{
	return msBetween(then, SDL_GetPerformanceCounter());
}

void MainGame::recordFrameTime()
{
	Uint64 now = SDL_GetPerformanceCounter();
	if (frameStart != 0)
	{
		double frameMs = msBetween(frameStart, now);
		deltaSeconds = (float)(frameMs / 1000.0); // dt for move.comp next frame
		counter += deltaSeconds;
		frameMsTotal += frameMs;
	}
	frameStart = now;

	framesTimed++;
	if (framesTimed == FRAMES_PER_TIMING_PRINT)
	{
		// Mode 2's visible count is only on the GPU. Reading it makes the CPU wait for
		// the GPU to finish the frame, so it is read here, once per line, not every frame.
		if (mode == DrawMode::COMPUTE_MOVE)
			glGetNamedBufferSubData(indirectBuffer, offsetof(DrawElementsIndirectCommand, instanceCount), sizeof(GLuint), &visibleCount);

		static const char* names[] = { "", "cpu update", "compute move" };
		std::cout << names[(int)mode] << "  " << objectCount << " objects"
		          << "  cull " << (cullOn ? (frustumFrozen ? "frozen" : "on") : "off")
		          << " (" << visibleCount << " drawn)"
		          << "  update " << updateMsTotal / framesTimed << " ms"
		          << "  submit " << submitMsTotal / framesTimed << " ms"
		          << "  compute " << timers.averageMs(TIME_COMPUTE) << " ms"
		          << "  draw " << timers.averageMs(TIME_DRAW) << " ms"
		          << "  frame " << frameMsTotal / framesTimed << " ms" << std::endl;
		updateMsTotal = submitMsTotal = frameMsTotal = 0.0;
		framesTimed = 0;
		timers.reset();
	}
}

void MainGame::gameLoop()
{
	while (_gameState != GameState::EXIT)
	{
		processInput();
		drawGame();
	}
}

void MainGame::processInput()
{
	SDL_Event evnt;
	while (SDL_PollEvent(&evnt))
	{
		switch (evnt.type)
		{
		case SDL_QUIT:
			_gameState = GameState::EXIT;
			break;
		case SDL_KEYDOWN:
			if (evnt.key.repeat) // a held key must not fire again
				break;
			if (evnt.key.keysym.sym >= SDLK_1 && evnt.key.keysym.sym <= SDLK_2)
				setMode((DrawMode)(evnt.key.keysym.sym - SDLK_1 + 1));
			if (evnt.key.keysym.sym == SDLK_c)
			{
				cullOn = !cullOn;
				std::cout << "frustum culling " << (cullOn ? "on" : "off") << std::endl;
			}
			if (evnt.key.keysym.sym == SDLK_f)
			{
				frustumFrozen = !frustumFrozen;
				if (frustumFrozen)
					cullOn = true;
				std::cout << (frustumFrozen ? "frustum frozen: fly back (S) to see the culled objects missing"
				                            : "frustum follows the camera again") << std::endl;
			}
			if (evnt.key.keysym.sym == SDLK_r)
				placeCamera();
			if (evnt.key.keysym.sym == SDLK_t)
			{
				terrainOn = !terrainOn;
				std::cout << "terrain " << (terrainOn ? "on" : "off") << std::endl;
			}
			if (evnt.key.keysym.sym == SDLK_UP || evnt.key.keysym.sym == SDLK_DOWN)
			{
				const bool up = (evnt.key.keysym.sym == SDLK_UP);
				if (up && objectCount * 10 > MAX_OBJECT_COUNT)
					std::cout << "already at the ceiling: " << MAX_OBJECT_COUNT << " objects" << std::endl;
				else if (!up && objectCount / 10 < MIN_OBJECT_COUNT)
					std::cout << "already at the floor: " << MIN_OBJECT_COUNT << " objects" << std::endl;
				else
				{
					objectCount = up ? objectCount * 10 : objectCount / 10;
					std::cout << "object count " << objectCount << std::endl;
					layoutGrid();
					placeCamera();
				}
			}
			break;
		case SDL_MOUSEBUTTONDOWN:
			if (evnt.button.button == SDL_BUTTON_LEFT) dragging = true;
			break;
		case SDL_MOUSEBUTTONUP:
			if (evnt.button.button == SDL_BUTTON_LEFT) dragging = false;
			break;
		case SDL_MOUSEMOTION:
			if (dragging)
			{
				camYaw -= evnt.motion.xrel * MOUSE_LOOK;
				camPitch -= evnt.motion.yrel * MOUSE_LOOK;
			}
			break;
		}
	}
}

void MainGame::drawGame()
{
	_gameDisplay.clearDisplay(0.8f, 0.8f, 0.8f, 1.0f);

	// update: CPU time making the per-object data. Mode 1 the loop, mode 2 the dispatch.
	Uint64 t0 = SDL_GetPerformanceCounter();
	updateFlyCamera();
	updateFrustum();
	updateCameraBuffer();
	timers.begin(TIME_COMPUTE); // nothing is dispatched in mode 1, so it reads ~0
	switch (mode)
	{
	case DrawMode::CPU_UPDATE:   updateTransforms();   break;
	case DrawMode::COMPUTE_MOVE: dispatchMove();       break;
	}
	if (terrainOn)
		dispatchTerrain(); // inside the compute timer
	timers.end();
	updateMsTotal += msSince(t0);

	timers.begin(TIME_DRAW);
	skybox.draw(&myCamera); // binds its own cubemap to unit 0
	if (terrainOn)
		drawTerrain();

	// submit: CPU time to issue the draw, not to run it. Mode 1 also issues its upload here.
	Uint64 t1 = SDL_GetPerformanceCounter();
	if (mode == DrawMode::CPU_UPDATE)
		uploadTransforms();
	drawInstanced();
	submitMsTotal += msSince(t1);
	timers.end();

	_gameDisplay.swapBuffer();
	timers.endFrame();   // outside the CPU regions: reading last frame's queries can wait
	recordFrameTime();
}
