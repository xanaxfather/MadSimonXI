#pragma once

#include <Windows.h>
#include <gl/GL.h>

// What Windows doesn't declare of OpenGL, for everything that has shaders of its own.
struct ShaderFunctions_t
{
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
	void(APIENTRY *Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
	void(APIENTRY *Uniform4fv)(GLint, GLsizei, const GLfloat *);
};
