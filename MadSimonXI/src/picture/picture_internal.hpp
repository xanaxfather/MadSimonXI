#pragma once

#include "picture.hpp"
#include "fixes/patch.hpp"
#include "utils/shader_functions.hpp"

#include <GL/gl.h>
#include <initializer_list>

namespace Picture
{
	struct Gl_t : ShaderFunctions_t
	{
		decltype(&::glCopyTexImage2D) CopyTexImage2D;
		decltype(&::glCopyTexSubImage2D) CopyTexSubImage2D;
		decltype(&::glGetFloatv) GetFloatv;
		decltype(&::glGetIntegerv) GetIntegerv;
		decltype(&::glGetTexImage) GetTexImage;
		decltype(&::glGetTexLevelParameteriv) GetTexLevelParameteriv;
		decltype(&::glGetTexParameteriv) GetTexParameteriv;
		void(APIENTRY *BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum); // May be missing
		decltype(&::glIsEnabled) IsEnabled;
		decltype(&::glViewport) Viewport;
		decltype(&::glPushMatrix) PushMatrix;
		decltype(&::glPopMatrix) PopMatrix;
		decltype(&::glTexParameterf) TexParameterf;

		void(APIENTRY *BlendEquation)(GLenum);
		void(APIENTRY *GenQueries)(GLsizei, GLuint *);
		void(APIENTRY *BeginQuery)(GLenum, GLuint);
		void(APIENTRY *EndQuery)(GLenum);
		void(APIENTRY *GetQueryObjectuiv)(GLuint, GLenum, GLuint *);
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
		COPY_WORLD, // The color, for mirrors
		COPY_FAR, // How far away things are, see ReadyDistances
		COPY_FAR_2,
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
	extern void ReadFog(float (&fog)[4]); // Kind (0 none, 1 linear, 2 and 3 exponential), density, start, end
	extern void DrawFlat(); // Over the whole picture: no depth, blending or cutting. After PushAttrib
	extern void Prepare(Copy_t copy, const View_t &view);
	extern void PrepareWorld(const View_t &view); // The color, as it was when the world was complete. Once in each frame
	extern void PreparePart(const View_t &view, const int (&part)[4]); // Only this part is from now, the rest from the last frame. Left, bottom, right, top
	extern Copy_t PrepareSmallWorld(const View_t &view); // Enough for a mirror. Which copy it is in, and bound
	extern void Bind(int unit, Copy_t copy);

	// Distances in the size of the shadows and the air, once in each frame. Points all over the
	// full size take long to read. Leaves the first texture unit active.
	extern bool ReadyDistances(const View_t &view);
	extern Copy_t gDistances; // The last ones

	// Between these two, everything goes into one of the smaller pictures.
	extern bool DrawInto(Copy_t copy, const View_t &view);
	extern void DrawBack(const View_t &view);

	// The whole picture, for shaders with a vertex shader that wants no matrix
	extern const char *c_whole;
	extern void DrawQuad();

	// The functions that every shader here starts with
	extern const char *c_common;
	extern void SetView(GLuint program, const View_t &view);

	// The far surroundings in all directions, for reflections. See surroundings.cpp
	extern const char *c_look_around;
	extern void ResetAround(); // A new map
	extern void StartAround(); // A new frame
	extern bool PaintAround(const View_t &view, Copy_t world = COPY_COLOR);
	extern void BindAround(GLuint program); // Units 4 and 6
	extern void SendCamera(GLuint program); // right, up, back

	// What is made in smaller pictures first and then goes over the whole one. With many
	// frames in a second each is made anew in every second to fourth one, and moved in between.
	enum Layer_t : int
	{
		LAYER_SHADE,
		LAYER_WET,
		LAYER_AIR,
		LAYER_COUNT,
	};

	struct Layers_t
	{
		bool has[LAYER_COUNT]; // In this frame
		Copy_t shade, air_far; // Where the last ones are. The distances belong to the air
		float strength; // Of the shade
		float state[4]; // Of the ground: wet, rain, time, strength
	};
	extern Layers_t gLayers;
	extern void StartLayers(); // A new frame
	extern int gFrame, gTurns; // Turns: in how many frames each is made once
	extern bool IsLayerDue(Layer_t layer, const View_t &view); // No: the last one is used again
	extern void KeepLayer(Layer_t layer, const View_t &view, bool has_any);
	extern void LayAir(const View_t &view); // Over the picture, see DrawAir
	extern void WayBack(const float (&then)[16], const float (&now)[16], float (&out)[12]); // From the eyes now to the eyes then
	extern const char *c_ground; // Starts with uv. Where the ground is open to the rain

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
