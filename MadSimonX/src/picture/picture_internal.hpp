#pragma once

#include "picture.hpp"
#include "fixes/patch.hpp"

#include <GL/gl.h>
#include <initializer_list>

namespace Picture
{
	struct Gl_t
	{
		decltype(&::glCopyTexImage2D) CopyTexImage2D;
		decltype(&::glCopyTexSubImage2D) CopyTexSubImage2D;
		decltype(&::glGetFloatv) GetFloatv;
		decltype(&::glGetIntegerv) GetIntegerv;
		decltype(&::glGetTexImage) GetTexImage;
		decltype(&::glGetTexLevelParameteriv) GetTexLevelParameteriv;
		decltype(&::glGetTexParameteriv) GetTexParameteriv;
		decltype(&::glIsEnabled) IsEnabled;
		decltype(&::glViewport) Viewport;
		decltype(&::glPushMatrix) PushMatrix;
		decltype(&::glPopMatrix) PopMatrix;
		decltype(&::glTexParameterf) TexParameterf;

		GLuint(APIENTRY *CreateShader)(GLenum);
		void(APIENTRY *ShaderSource)(GLuint, GLsizei, const char *const *, const GLint *);
		void(APIENTRY *CompileShader)(GLuint);
		void(APIENTRY *GetShaderiv)(GLuint, GLenum, GLint *);
		void(APIENTRY *GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, char *);
		void(APIENTRY *DeleteShader)(GLuint);
		GLuint(APIENTRY *CreateProgram)();
		void(APIENTRY *AttachShader)(GLuint, GLuint);
		void(APIENTRY *LinkProgram)(GLuint);
		void(APIENTRY *GetProgramiv)(GLuint, GLenum, GLint *);
		void(APIENTRY *UseProgram)(GLuint);
		GLint(APIENTRY *GetUniformLocation)(GLuint, const char *);
		void(APIENTRY *Uniform1i)(GLint, GLint);
		void(APIENTRY *BlendEquation)(GLenum);
		void(APIENTRY *GenQueries)(GLsizei, GLuint *);
		void(APIENTRY *BeginQuery)(GLenum, GLuint);
		void(APIENTRY *EndQuery)(GLenum);
		void(APIENTRY *GetQueryObjectuiv)(GLuint, GLenum, GLuint *);
		void(APIENTRY *Uniform1f)(GLint, GLfloat);
		void(APIENTRY *Uniform2f)(GLint, GLfloat, GLfloat);
		void(APIENTRY *Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
		void(APIENTRY *Uniform4fv)(GLint, GLsizei, const GLfloat *);
		void(APIENTRY *GenFramebuffers)(GLsizei, GLuint *);
		void(APIENTRY *BindFramebuffer)(GLenum, GLuint);
		void(APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
		GLenum(APIENTRY *CheckFramebufferStatus)(GLenum);
		void(APIENTRY *GenerateMipmap)(GLenum);
	};

	extern Gl_t gl;
	extern cvar_t *gWater, *gOcclusion;

	// False on a graphics card without shaders.
	extern bool HasGl();

	// How many pixels of the picture are one of a smaller one, on each side
	struct View_t;
	enum Copy_t : int;
	extern int Divide(Copy_t copy, const View_t &view);

	extern GLuint MakeProgram(const char *name, const char *vertex, const char *fragment);

	// A copy of what is drawn so far, in the size of the picture
	enum Copy_t : int
	{
		COPY_COLOR,
		COPY_DEPTH,

		COPY_VIEW, // Only for DrawOcclusionView

		// Not copies, but smaller pictures to draw into
		COPY_HALF,
		COPY_SHADE,
		COPY_SHADE_2,
		COPY_SHADE_OLD, // The last frame, and this one
		COPY_SHADE_NEW,
		COPY_WET,
		COPY_FAR, // How far away things are, see ReadyDistances
		COPY_AIR,
		COPY_AIR_2,
		COPY_GLOW,
		COPY_GLOW_2,
		COPY_SMALL,
		COPY_STEPS,
		COPY_WIDE,
		COPY_WIDE_2,

		COPY_COUNT,
	};

	struct View_t
	{
		int box[4];
		float projection[4]; // Width, height, and the two numbers for the depth
		float range[2];
		int screen; // What the game draws into
	};

	extern View_t GetView();
	extern void Prepare(Copy_t copy, const View_t &view);
	extern void PrepareWorld(const View_t &view); // The color, as it was when the world was complete. Once in each frame
	extern void Bind(int unit, Copy_t copy);

	// Distances in the size of the shadows and the air, once in each frame. Points all over the
	// full size take long to read. Leaves the first texture unit active.
	extern bool ReadyDistances(const View_t &view);

	// Between these two, everything goes into one of the smaller pictures.
	extern bool DrawInto(Copy_t copy, const View_t &view);
	extern void DrawBack(const View_t &view);

	// The whole picture, for shaders with a vertex shader that wants no matrix
	extern const char *c_whole;
	extern void DrawQuad();

	// The functions that every shader here starts with
	extern const char *c_common;
	extern void SetView(GLuint program, const View_t &view);

	// The far surroundings in all directions, for reflections. See around.cpp
	extern const char *c_look_around;
	extern void ResetAround(); // A new map
	extern void StartAround(); // A new frame
	extern bool PaintAround(const View_t &view);
	extern void BindAround(GLuint program); // Units 4 and 6
	extern void SendCamera(GLuint program); // right, up, back

	extern void RegisterLens();
	extern void RegisterOcclusionView();
	extern void Focus(const ref_params_s *view);

	extern void RegisterPolish();
	extern bool InstallPolish();
	extern void StartPolish(); // Before a frame is drawn
	extern bool CanEnlarge(); // The last pass works

	// The world in fewer pixels than the screen has, see resolution.cpp
	extern bool IsPart();
	extern const int *WholeBox();
	extern bool IsPolished(); // Already done in this frame. Forgets it
	extern bool InstallResolution(const Fixes::Module &engine);
	extern bool HasOwnWater(); // And not the one of the game

	// A light of the game, of which there are 32
	struct Light_t
	{
		Vector origin;
		float radius;
		Vector color;
		float die, decay;
		int key;
		Vector angles;
		float cone[2];
		char picture[64];
	};

	static_assert(sizeof(Light_t) == 0x7C);

	extern void RegisterAir();
	extern bool NeedsDepth(); // Whether there can be light or mist in the air

	extern void RegisterSoft();
	extern bool ReadySoft(); // Makes its shader
	extern void StartSoft(); // A new frame
	extern bool InstallSoft();
}
