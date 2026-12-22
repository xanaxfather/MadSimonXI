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
		void(APIENTRY *Uniform1f)(GLint, GLfloat);
		void(APIENTRY *Uniform2f)(GLint, GLfloat, GLfloat);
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

	extern GLuint MakeProgram(const char *name, const char *vertex, const char *fragment);

	// A copy of what is drawn so far, in the size of the picture
	enum Copy_t
	{
		COPY_COLOR,
		COPY_DEPTH,
		COPY_HALF, // Not a copy: half the size, to draw into
		COPY_COUNT,
	};

	struct View_t
	{
		int box[4];
		float projection[4]; // Width, height, and the two numbers for the depth
		float range[2];
	};

	extern View_t GetView();
	extern void Prepare(Copy_t copy, const View_t &view);
	extern void Bind(int unit, Copy_t copy);

	// The functions that every shader here starts with
	extern const char *c_common;
	extern void SetView(GLuint program, const View_t &view);

	extern void RegisterLens();
	extern void Focus(const ref_params_s *view);

	extern void RegisterSoft();
	extern void StartSoft(); // A new frame
	extern bool InstallSoft();
}
