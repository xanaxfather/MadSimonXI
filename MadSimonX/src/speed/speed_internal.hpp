#pragma once

#include "speed.hpp"

#include "core/global.hpp"
#include "fixes/patch.hpp"

#include <gl/GL.h>

namespace Speed
{
	// What OpenGL has after version 1.1.
	constexpr GLenum TEXTURE0 = 0x84C0;
	constexpr GLenum ARRAY_BUFFER = 0x8892;
	constexpr GLenum STATIC_DRAW = 0x88E4;
	constexpr GLenum STREAM_DRAW = 0x88E0;

	struct Gl_t
	{
		GLuint(APIENTRY *CreateShader)(GLenum);
		void(APIENTRY *ShaderSource)(GLuint, GLsizei, const char **, const GLint *);
		void(APIENTRY *CompileShader)(GLuint);
		void(APIENTRY *GetShaderiv)(GLuint, GLenum, GLint *);
		void(APIENTRY *GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, char *);
		void(APIENTRY *DeleteShader)(GLuint);
		GLuint(APIENTRY *CreateProgram)();
		void(APIENTRY *AttachShader)(GLuint, GLuint);
		void(APIENTRY *BindAttribLocation)(GLuint, GLuint, const char *);
		void(APIENTRY *LinkProgram)(GLuint);
		void(APIENTRY *GetProgramiv)(GLuint, GLenum, GLint *);
		void(APIENTRY *UseProgram)(GLuint);
		GLint(APIENTRY *GetUniformLocation)(GLuint, const char *);
		void(APIENTRY *Uniform1i)(GLint, GLint);
		void(APIENTRY *Uniform1f)(GLint, GLfloat);
		void(APIENTRY *Uniform2f)(GLint, GLfloat, GLfloat);
		void(APIENTRY *Uniform3fv)(GLint, GLsizei, const GLfloat *);
		void(APIENTRY *Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
		void(APIENTRY *Uniform4fv)(GLint, GLsizei, const GLfloat *);
		void(APIENTRY *VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
		void(APIENTRY *EnableVertexAttribArray)(GLuint);
		void(APIENTRY *DisableVertexAttribArray)(GLuint);
		void(APIENTRY *GenBuffers)(GLsizei, GLuint *);
		void(APIENTRY *BindBuffer)(GLenum, GLuint);
		void(APIENTRY *BufferData)(GLenum, ptrdiff_t, const void *, GLenum);
		void(APIENTRY *DeleteBuffers)(GLsizei, const GLuint *);
		void(APIENTRY *MultiDrawArrays)(GLenum, const GLint *, const GLsizei *, GLsizei);
		void(APIENTRY *ClientActiveTexture)(GLenum);

		decltype(&::glDrawArrays) DrawArrays;
		decltype(&::glEnableClientState) EnableClientState;
		decltype(&::glDisableClientState) DisableClientState;
		decltype(&::glVertexPointer) VertexPointer;
		decltype(&::glColorPointer) ColorPointer;
		decltype(&::glTexCoordPointer) TexCoordPointer;
		decltype(&::glColor4f) Color4f;
		decltype(&::glTexCoord2f) TexCoord2f;
		decltype(&::glGetIntegerv) GetIntegerv;
		decltype(&::glGetFloatv) GetFloatv;
		decltype(&::glIsEnabled) IsEnabled;
	};

	extern Gl_t gl;

	// False when the graphics driver is too old. Looks only once.
	extern bool HasGl();

	// A vertex shader, the rest of the drawing stays as it is. The names start at attribute 5. Zero if it fails.
	extern GLuint MakeProgram(const char *name, const char *vertex, std::initializer_list<const char *> attributes, const char *fragment = nullptr);

	//
	// The game has the OpenGL functions in a table, and draws with them alone. While
	// something is drawn, ours can stand in it.
	//
	enum Slot_t
	{
		SLOT_BEGIN = 2,
		SLOT_COLOR4F = 9,
		SLOT_COLOR_MASK = 11,
		SLOT_DEPTH_FUNC = 17,
		SLOT_DRAW_ARRAYS = 20,
		SLOT_END = 24,
		SLOT_MATRIX_MODE = 37,
		SLOT_TEX_COORD2F = 53,
		SLOT_VERTEX3F = 66,
		SLOT_COUNT = 114,
	};

	extern void **gTable;

	// Where something of client.dll is.
	extern BYTE *gClient;

	template <typename T = BYTE>
	T *ClientAt(uintptr_t offset) { return reinterpret_cast<T *>(gClient + offset); }

	// For smn_frame_times.
	enum Part_t
	{
		PART_WALLS,
		PART_LIGHTS,
		PART_MODELS,
		PART_COUNT,
	};

	struct Counts_t
	{
		int polygons, wall_calls, gpu_meshes, cpu_meshes, effects, triangles;
	};

	extern Counts_t gCounts;

	// How long something takes, while somebody wants to know.
	class Timer
	{
	public:
		explicit Timer(Part_t part);
		~Timer();

		bool IsOn() const { return mStart != 0; }

	private:
		Part_t mPart;
		LONGLONG mStart;
	};

	extern bool InstallWalls(const Fixes::Module &client);
	extern void ResetWalls();

	extern bool InstallModels(const Fixes::Module &client);
	extern bool InstallOrder(const Fixes::Module &engine);
	extern bool InstallLookups(const Fixes::Module &engine);
	extern void ResetModels();

	// Smaller versions of the pictures of props, see small_pictures.cpp
	extern void RegisterSmallPictures();
	extern void StartSmallPictures(); // Before each frame
	extern void UseSmallPicture(GLuint name, bool has_holes);
	extern void ForgetSmallPictures();

	// Shadows of the flashlight, see lamp_shadow.cpp
	extern void RegisterLampShadow();
	extern void ResetLampShadow();
	extern void ForgetCasters(); // Their buffers are about to go
	extern void DrawLampShadow(); // Before the walls
	extern bool IsShadowLamp(const void *lamp);
	extern void AddBuilt(const cl_entity_t *entity); // A door or a crate that was drawn
	extern bool HasFlashlightMap();
	extern bool WantsCasters();
	extern void StartCaster(const cl_entity_t *entity, GLuint buffer, int stride, int picture_at, const float *bones, int count, const Vector &low, const Vector &high);
	extern void AddCasterPart(int first, int count, GLuint texture, float s, float t);
	extern const char *c_lamp_shadow; // For a shader: lamp_shadow(place in the picture of the lamp)
	extern void SendLampShadow(GLuint program, bool has_map, const float *view = nullptr);
	extern void KeepBeam();
	extern int BeamUnit(); // Where the picture of the beam is, or -1

	// The same for the lamps of the map
	extern void DrawRoomShadows(); // Before the walls
	extern bool HasRoomLamps();
	extern Vector RoomMoved(const void *lamp);
	extern float RoomLamp(const void *lamp, float *tile = nullptr); // How strong its shadows are, and where they are in the picture
	extern void BindRoomMap(GLuint program);
	extern void SendRoomLamp(GLuint program, const void *lamp, const float *view);
	extern const char *c_room_shadow; // For a shader: room_shadow(way from the lamp, tile)

	extern bool InstallEffects(const Fixes::Module &client);

	extern void RegisterMemory();
	extern void RegisterStart();

	extern cvar_t *gBatchWalls, *gGpuModels, *gSoftHighlights;

	// The text of an effect, read once. Null if there is none.
	extern BYTE *ReadEffect(const char *path, int *length);
}
