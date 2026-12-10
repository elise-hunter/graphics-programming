#include "LavaLamp.h"
#include "WaxSimulation.h"
#include <glm\gtx\transform.hpp>
#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <string>
#include <cmath>

static const char* RES = "..\\res\\";

// the room, in lamp-sized units (the lamp is 3.7 units tall, about 40 cm)
static const glm::vec3 ROOM_MIN(-16.0f, -7.5f, -12.0f);
static const glm::vec3 ROOM_MAX(16.0f, 14.0f, 12.0f);
static const glm::vec3 TABLE_MIN(-6.0f, -0.45f, -4.0f);
static const glm::vec3 TABLE_MAX(6.0f, 0.0f, 4.0f);
static const float TABLE_EDGE_GAP = 0.8f; // the lamp's base stays this far from the edge

static const int CUBEMAP_SIZE = 256;
static const glm::vec3 WARM_WHITE(1.0f, 0.72f, 0.45f);
static const float LAMP_LIGHT_STRENGTH = 9.0f;
static const glm::vec3 ROOM_AMBIENT(0.018f, 0.020f, 0.030f);
static const glm::vec3 LAMP_BOUNCE(0.03f, 0.022f, 0.015f); // extra ambient: lamp light bouncing off the walls
static const glm::vec3 MOONLIGHT(0.05f, 0.07f, 0.13f);
static const float EXPOSURE = 1.6f;

static const glm::vec3 CAMERA_TARGET(0.0f, 1.8f, 0.0f);
static const float CAMERA_FOV = glm::radians(50.0f);

LavaLamp::LavaLamp()
{
	blobCulling = true;
	showTimings = false;
	cpuFrameMsTotal = 0.0;
	timingClock = 0.0f;
	running = true;
	cameraUBO = 0;
	cubeOn = cubeOff = 0;
	yaw = 0.35f;
	pitch = 0.18f;
	distance = 9.0f;
	dragging = false;
	time = 0.0f;
	lastCounter = 0;
}

LavaLamp::~LavaLamp()
{
	glDeleteTextures(1, &cubeOn);
	glDeleteTextures(1, &cubeOff);
	glDeleteBuffers(1, &cameraUBO);
}

void LavaLamp::run()
{
	init();
	lastCounter = SDL_GetPerformanceCounter();
	while (running)
	{
		const Uint64 now = SDL_GetPerformanceCounter();
		const float dt = (float)((now - lastCounter) / (double)SDL_GetPerformanceFrequency());
		lastCounter = now;

		processInput();
		update(dt);
		render();
		display.swapBuffer();

		timers.endFrame();
		cpuFrameMsTotal += dt * 1000.0;
		if (showTimings)
		{
			timingClock += dt;
			if (timingClock >= 1.0f)
				printTimings("last second");
		}
	}
}

// one line: average GPU ms per pass since the last reset, and the wall-clock frame
void LavaLamp::printTimings(const char* label)
{
	const int frames = std::max(timers.framesTimed(), 1);
	std::cout << label << ":  room " << timers.averageMs(TIME_ROOM)
	          << " ms  metal " << timers.averageMs(TIME_METAL)
	          << " ms  glass+wax " << timers.averageMs(TIME_GLASS)
	          << " ms  | GPU " << timers.totalAverageMs()
	          << " ms  frame " << cpuFrameMsTotal / frames << " ms" << std::endl;
	timers.reset();
	cpuFrameMsTotal = 0.0;
	timingClock = 0.0f;
}

void LavaLamp::init()
{
	display.initDisplay();
	SDL_GL_SetSwapInterval(1); // vsync: no tearing, and no faster than the screen
	SDL_SetWindowTitle(SDL_GL_GetCurrentWindow(), "Lava lamp");
	glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

	glCreateBuffers(1, &cameraUBO);
	glNamedBufferStorage(cameraUBO, sizeof(CameraData), nullptr, GL_DYNAMIC_STORAGE_BIT);
	glBindBufferBase(GL_UNIFORM_BUFFER, 0, cameraUBO);

	loadShaders();

	LampGeometry::buildRoom(roomMesh, ROOM_MIN, ROOM_MAX);
	LampGeometry::buildTable(tableMesh, TABLE_MIN, TABLE_MAX, ROOM_MIN.y);
	LampGeometry::buildBase(baseMesh);
	LampGeometry::buildGlass(glassMesh, bottle);
	LampGeometry::buildCap(capMesh, bottle);

	const std::string res = RES;
	metalTexture.init(res + "textures\\brushed_metal.png");
	smudgeTexture.init(res + "textures\\glass_smudge.png");

	camera.initCamera(glm::vec3(0.0f), CAMERA_FOV, display.getWidth() / display.getHeight(), 0.05f, 100.0f);
	placeCamera();

	lamp.setBounds(glm::vec2(TABLE_MIN.x + TABLE_EDGE_GAP, TABLE_MIN.z + TABLE_EDGE_GAP),
	               glm::vec2(TABLE_MAX.x - TABLE_EDGE_GAP, TABLE_MAX.z - TABLE_EDGE_GAP));

	sky.init(Skybox::facesIn(res + "skybox\\"));

	captureRoomCubemaps();
	timers.init(TIME_SECTIONS);
	printHelp();
}

void LavaLamp::loadShaders()
{
	const std::string res = RES;
	roomShader.init(res + "scene.vert", res + "room.frag");
	metalShader.init(res + "lamp.vert", res + "shaderGeoText.geom", res + "lamp_metal.frag");
	glassShader.init(res + "lamp.vert", res + "shaderGeoText.geom", res + "lamp_glass.frag");

	// texture units never change: point every sampler at its unit once
	for (Shader* s : { &metalShader, &glassShader })
	{
		s->setSampler("cubeOn", 0);
		s->setSampler("cubeOff", 1);
	}
	metalShader.setSampler("metalTexture", 2);
	glassShader.setSampler("smudgeTexture", 2);

	// values that never change
	roomShader.setVec3("roomMin", ROOM_MIN);
	for (Shader* s : { &roomShader, &metalShader, &glassShader })
		s->setFloat("exposure", EXPOSURE);

	glassShader.setFloat("glassBottom", bottle.bottomY);
	glassShader.setFloat("glassHeight", bottle.height);
	glassShader.setFloat("radiusBottom", bottle.radiusBottom);
	glassShader.setFloat("radiusTop", bottle.radiusTop);
	glassShader.setFloat("bulge", bottle.bulge);
	glassShader.setFloat("bulgePower", bottle.bulgePower);
	glassShader.setFloat("glassWall", bottle.wall);
}

// cubemaps

// Render the room six times, once per face, from the middle of the lamp's glass.
// Twice: lamp on (warm and bright) and lamp off (dark). The glass and the cap mix them.
void LavaLamp::captureRoomCubemaps()
{
	const glm::vec3 eye(0.0f, bottle.bottomY + bottle.height * 0.5f, 0.0f);

	Lighting on;
	on.lightPos = eye;
	on.lightColour = WARM_WHITE * LAMP_LIGHT_STRENGTH;
	on.ambient = ROOM_AMBIENT + LAMP_BOUNCE;
	on.moonColour = MOONLIGHT;
	on.poolCentre = glm::vec3(0.0f, TABLE_MAX.y, 0.0f);
	on.poolColour = WARM_WHITE * 0.8f; // the lamp's own pool, as seen from inside the glass

	Lighting off = on;
	off.lightColour = glm::vec3(0.0f);
	off.poolColour = glm::vec3(0.0f);
	off.ambient = ROOM_AMBIENT;

	const int levels = 1 + (int)std::floor(std::log2((float)CUBEMAP_SIZE));
	for (GLuint* cube : { &cubeOn, &cubeOff })
	{
		glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, cube);
		glTextureStorage2D(*cube, levels, GL_RGBA16F, CUBEMAP_SIZE, CUBEMAP_SIZE); // linear light, tone mapped by the reader
		glTextureParameteri(*cube, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTextureParameteri(*cube, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTextureParameteri(*cube, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTextureParameteri(*cube, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTextureParameteri(*cube, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
	}

	captureCubemap(cubeOn, eye, on);
	captureCubemap(cubeOff, eye, off);
}

void LavaLamp::captureCubemap(GLuint cubemap, const glm::vec3& eye, const Lighting& lighting)
{
	GLuint fbo, depth;
	glCreateFramebuffers(1, &fbo);
	glCreateRenderbuffers(1, &depth);
	glNamedRenderbufferStorage(depth, GL_DEPTH_COMPONENT24, CUBEMAP_SIZE, CUBEMAP_SIZE);
	glNamedFramebufferRenderbuffer(fbo, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);

	// The standard cubemap face directions and up vectors. Camera always keeps y up,
	// which cannot look straight up or down, so the faces fill CameraData directly.
	const glm::vec3 forward[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	const glm::vec3 up[6] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 } };
	CameraData faceCamera;
	faceCamera.projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.05f, 100.0f);
	faceCamera.position = eye;
	faceCamera.pad = 0.0f;

	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glViewport(0, 0, CUBEMAP_SIZE, CUBEMAP_SIZE);
	for (int face = 0; face < 6; face++)
	{
		glNamedFramebufferTextureLayer(fbo, GL_COLOR_ATTACHMENT0, cubemap, 0, face);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		faceCamera.view = glm::lookAt(eye, eye + forward[face], up[face]);
		uploadCamera(faceCamera);
		drawRoom(lighting, false, faceCamera.view, faceCamera.projection);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, (int)display.getWidth(), (int)display.getHeight());

	glGenerateTextureMipmap(cubemap);   // the blurred levels are the rough reflections
	glDeleteRenderbuffers(1, &depth);
	glDeleteFramebuffers(1, &fbo);
}

// input

void LavaLamp::printHelp() const
{
	std::cout << "\nLava lamp controls\n"
	          << "- W A S D        move the lamp on the table (hold Shift to move fast and shake it)\n"
	          << "- Space          explode the lamp\n"
	          << "- C              next wax colour (red, orange, yellow, green, blue, indigo, violet)\n"
	          << "- O              lamp on / off\n"
	          << "- T              print GPU time per pass every second\n"
	          << "- B              blob culling on / off (each pixel marches only the wax near its ray)\n"
	          << "- arrows / drag  orbit the camera, mouse wheel to zoom\n"
	          << "- H              this help      Esc  quit\n" << std::endl;
}

void LavaLamp::processInput()
{
	SDL_Event e;
	while (SDL_PollEvent(&e))
	{
		switch (e.type)
		{
		case SDL_QUIT:
			running = false;
			break;
		case SDL_KEYDOWN:
			if (e.key.repeat)
				break;
			switch (e.key.keysym.sym)
			{
			case SDLK_ESCAPE: running = false; break;
			case SDLK_SPACE:  lamp.explode(); break;
			case SDLK_c:
				lamp.nextColour();
				std::cout << "colour: " << lamp.colourName() << std::endl;
				break;
			case SDLK_o:
				lamp.toggleOn();
				std::cout << "lamp " << (lamp.isOn() ? "on" : "off") << std::endl;
				break;
			case SDLK_t:
				showTimings = !showTimings;
				timers.reset();
				cpuFrameMsTotal = 0.0;
				timingClock = 0.0f;
				std::cout << "GPU timings " << (showTimings ? "on" : "off") << std::endl;
				break;
			case SDLK_b:
				blobCulling = !blobCulling;
				std::cout << "blob culling " << (blobCulling ? "on" : "off") << std::endl;
				break;
			case SDLK_h: printHelp(); break;
			}
			break;
		case SDL_MOUSEBUTTONDOWN:
			if (e.button.button == SDL_BUTTON_LEFT) dragging = true;
			break;
		case SDL_MOUSEBUTTONUP:
			if (e.button.button == SDL_BUTTON_LEFT) dragging = false;
			break;
		case SDL_MOUSEMOTION:
			if (dragging)
			{
				yaw -= e.motion.xrel * 0.005f;
				pitch += e.motion.yrel * 0.005f;
			}
			break;
		case SDL_MOUSEWHEEL:
			distance -= e.wheel.y * 0.6f;
			break;
		}
	}

	// held keys: lamp movement relative to where the camera looks, and camera orbit
	const Uint8* keys = SDL_GetKeyboardState(nullptr);
	glm::vec2 move(0.0f);
	if (keys[SDL_SCANCODE_W]) move.y -= 1.0f;
	if (keys[SDL_SCANCODE_S]) move.y += 1.0f;
	if (keys[SDL_SCANCODE_A]) move.x -= 1.0f;
	if (keys[SDL_SCANCODE_D]) move.x += 1.0f;
	const float c = std::cos(yaw), s = std::sin(yaw);
	const glm::vec2 world(move.x * c + move.y * s, -move.x * s + move.y * c);
	lamp.setMoveInput(world, keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);

	const float orbit = 0.02f;
	if (keys[SDL_SCANCODE_LEFT])  yaw += orbit;
	if (keys[SDL_SCANCODE_RIGHT]) yaw -= orbit;
	if (keys[SDL_SCANCODE_UP])    pitch += orbit;
	if (keys[SDL_SCANCODE_DOWN])  pitch -= orbit;

	yaw = std::remainder(yaw, 2.0f * glm::pi<float>());
	pitch = std::min(std::max(pitch, -0.15f), 1.25f);
	distance = std::min(std::max(distance, 4.0f), 18.0f);
}

// frame

void LavaLamp::update(float dt)
{
	time += dt;
	lamp.update(dt);
}

// orbit: put the Camera on a sphere round the lamp and aim it at the lamp
void LavaLamp::placeCamera()
{
	const glm::vec3 offset(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
	glm::vec3 eye = CAMERA_TARGET + offset * distance;
	// stay inside the room
	eye = glm::clamp(eye, ROOM_MIN + glm::vec3(0.3f), ROOM_MAX - glm::vec3(0.3f));
	camera.setPos(eye);
	camera.setLook(CAMERA_TARGET);
}

LavaLamp::Lighting LavaLamp::liveLighting() const
{
	Lighting l;
	const glm::mat4 model = lamp.modelMatrix();
	l.lightPos = glm::vec3(model * glm::vec4(0.0f, bottle.bottomY + bottle.height * 0.4f, 0.0f, 1.0f));
	// the room takes the wax colour, mixed with the bulb's warm white
	const float hot = 0.6f + 0.4f * lamp.heat();
	l.lightColour = glm::mix(WARM_WHITE, lamp.colour(), 0.6f) * LAMP_LIGHT_STRENGTH * lamp.onAmount() * hot;
	l.ambient = ROOM_AMBIENT + LAMP_BOUNCE * lamp.onAmount();
	l.moonColour = MOONLIGHT;
	// the pool under the lamp: the wax's own colour, brighter as the wax heats and rises
	l.poolCentre = glm::vec3(lamp.position().x, TABLE_MAX.y, lamp.position().z);
	l.poolColour = glm::mix(lamp.colour(), WARM_WHITE, 0.1f) * 1.8f * lamp.onAmount() * (0.5f + 0.5f * lamp.heat())
	             * (1.0f - lamp.explodeAmount());
	return l;
}

void LavaLamp::uploadCamera(const CameraData& data)
{
	glNamedBufferSubData(cameraUBO, 0, sizeof(data), &data);
}

void LavaLamp::setLighting(Shader& shader, const Lighting& lighting)
{
	shader.setVec3("lightPos", lighting.lightPos);
	shader.setVec3("lightColour", lighting.lightColour);
	shader.setVec3("moonColour", lighting.moonColour);
}

// The sky first, at the far plane, then the room over it. The room shader leaves
// a hole where the window panes are, so the sky shows through only there.
void LavaLamp::drawRoom(const Lighting& lighting, bool toneMap, const glm::mat4& view, const glm::mat4& projection)
{
	sky.draw(view, projection);

	setLighting(roomShader, lighting);
	roomShader.setVec3("ambient", lighting.ambient);
	roomShader.setInt("toneMap", toneMap ? 1 : 0);
	roomShader.setFloat("time", time);
	roomShader.setVec3("poolCentre", lighting.poolCentre);
	roomShader.setVec3("poolColour", lighting.poolColour);
	roomShader.Bind();

	roomShader.setInt("material", 0);
	roomMesh.draw();
	roomShader.setInt("material", 1);
	tableMesh.draw();
}

void LavaLamp::drawLamp(const Lighting& lighting, bool timed)
{
	const glm::mat4 model = lamp.modelMatrix();
	const float explode = lamp.explodeAmount();

	// pieces tumble, so their backs show: no culling while the lamp is in pieces
	if (explode > 0.0f)
		glDisable(GL_CULL_FACE);

	for (Shader* s : { &metalShader, &glassShader })
	{
		s->setMat4("model", model);
		s->setFloat("explodeAmount", explode);
		s->setVec3("lightColour", lighting.lightColour);
	}

	// texture units: 0 and 1 the room cubemaps, 2 the metal's or the glass's own 2D texture
	Texture::controlledBind(0, cubeOn);
	Texture::controlledBind(1, cubeOff);

	// base and cap: brushed metal, environment mapped (Shader 2), exploding with
	// the brushed texture on every piece (Shader 1)
	metalShader.setVec3("lightPos", lighting.lightPos);
	metalShader.setFloat("lampOn", lamp.onAmount());
	metalTexture.Bind(2);
	metalShader.Bind();
	if (timed) timers.begin(TIME_METAL);
	baseMesh.draw();
	capMesh.draw();
	if (timed) timers.end();

	// glass and wax: Shaders 2 and 3
	// The wax's shape, once for the frame. The lag is in world space; the shader
	// works in lamp space, so turn it with the lamp (rotation only).
	const glm::mat4 invModel = glm::inverse(model);
	const glm::mat3 toLamp(invModel);
	const WaxShape wax = WaxSimulation::compute(bottle, time, lamp.heat(), lamp.settle(),
		toLamp * lamp.waxOffset(), toLamp * lamp.waxVelocity());
	glassShader.setVec4Array("waxSpheres", wax.spheres, WaxShape::SPHERE_COUNT);
	glassShader.setFloatArray("waxScaleY", wax.scaleY, WaxShape::SPHERE_COUNT);
	glassShader.setVec3("poolCentre", wax.poolCentre);
	glassShader.setVec3("poolScale", wax.poolScale);
	glassShader.setVec3("swingDir", wax.swingDir);
	glassShader.setFloat("swingStretch", wax.swingStretch);
	glassShader.setInt("blobCulling", blobCulling ? 1 : 0);

	glassShader.setVec3("moonColour", lighting.moonColour);
	glassShader.setFloat("lampOn", lamp.onAmount());
	glassShader.setVec3("waxColour", lamp.colour());
	glassShader.setMat4("invModel", invModel);
	smudgeTexture.Bind(2);
	glassShader.Bind();
	if (timed) timers.begin(TIME_GLASS);
	glassMesh.draw();
	if (timed) timers.end();

	glEnable(GL_CULL_FACE);
}

void LavaLamp::render()
{
	placeCamera();
	uploadCamera(camera.getBufferData());

	display.clearDisplay(0.0f, 0.0f, 0.0f, 1.0f);
	const Lighting lighting = liveLighting();
	timers.begin(TIME_ROOM); // sky, room and table
	drawRoom(lighting, true, camera.getView(), camera.getProjection());
	timers.end();
	drawLamp(lighting, true);
}
