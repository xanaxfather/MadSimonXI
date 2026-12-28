#include "picture_internal.hpp"

#include "utils/gfx.hpp"

using namespace Picture;

//
// What is behind the glass menu, out of focus. The textures are the ones of the
// bloom, which is long done when the menu is drawn.
//

static const char *c_shrink = R"(
varying vec2 uv;
uniform vec2 way;
void main()
{
	gl_FragColor = 0.25 * (texture2D(scene, uv + way) + texture2D(scene, uv - way)
		+ texture2D(scene, uv + vec2(way.x, -way.y)) + texture2D(scene, uv + vec2(-way.x, way.y)));
}
)";

static const char *c_soft = R"(
varying vec2 uv;
uniform vec2 way;
void main()
{
	gl_FragColor = texture2D(scene, uv) * 0.227027
		+ (texture2D(scene, uv + way * 1.384615) + texture2D(scene, uv - way * 1.384615)) * 0.316216
		+ (texture2D(scene, uv + way * 3.230769) + texture2D(scene, uv - way * 3.230769)) * 0.070270;
}
)";

static bool Pass(GLuint program, Copy_t from, Copy_t to, const View_t &view, float x, float y)
{
	if (!DrawInto(to, view))
		return false;
	gl.UseProgram(program);
	Bind(0, from);
	SetView(program, view);
	gl.Uniform2f(gl.GetUniformLocation(program, "way"), x / view.box[2], y / view.box[3]);
	DrawQuad();
	DrawBack(view);
	return true;
}

bool Picture::MakeFrost()
{
	static GLuint shrink, soft;
	static bool has_failed;
	if (has_failed || !U::Gfx::IsReady() || !HasGl())
		return false;

	if (!soft)
	{
		shrink = MakeProgram("smaller frost", c_whole, c_shrink);
		soft = MakeProgram("frost", c_whole, c_soft);
		if (!shrink || !soft)
		{
			has_failed = true;
			return false;
		}
	}

	Cost cost("glass menu");
	const auto &draw = U::Gfx::gl;
	draw.PushAttrib(GL_ALL_ATTRIB_BITS);
	DrawFlat();
	const auto view = GetView();
	Prepare(COPY_COLOR, view);
	const bool ok = Pass(shrink, COPY_COLOR, COPY_GLOW, view, 1, 1) && Pass(shrink, COPY_GLOW, COPY_WIDE, view, 4, 4)
		&& Pass(soft, COPY_WIDE, COPY_WIDE_2, view, 16, 0) && Pass(soft, COPY_WIDE_2, COPY_WIDE, view, 0, 16)
		&& Pass(soft, COPY_WIDE, COPY_WIDE_2, view, 24, 0) && Pass(soft, COPY_WIDE_2, COPY_WIDE, view, 0, 24);
	gl.UseProgram(0);
	draw.PopAttrib();
	has_failed = !ok;
	return ok;
}

void Picture::BindFrost()
{
	Bind(0, COPY_WIDE);
}
