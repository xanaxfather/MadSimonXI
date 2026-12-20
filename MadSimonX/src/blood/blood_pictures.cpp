#include "blood_internal.hpp"
#include "common/weapons.hpp"
#include "blood_paint.hpp"

#include "fixes/patch.hpp"

#include "utils/gfx.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <map>


//
// The game binds the pictures of a model while it draws it. For a bloody weapon
// another picture is put in their place: a copy with blood on it, which is made in
// the background when the stage changes.
//

using namespace Blood;
using U::Gfx::gl;

// Pictures that the game loads by itself, for the outfits and for co-op
struct Replacement_t
{
	uintptr_t id, is_loaded;
	const char *texture; // It takes the place of the textures with this in their name.
};

static constexpr Replacement_t c_replacements[] =
{
	{ 0x4D26BC, 0x4D26C6, "sleeve" },
	{ 0x4D26DC, 0x4D26D3, "sleeve" }, // Police
	{ 0x4D26C8, 0x4D26C7, "fingers" },
	{ 0x4D26CC, 0x4D26D0, "glove" },
};

namespace // Other files have a Picture_t as well
{
	struct Picture_t
	{
		GLuint source;
		int texture;
		bool is_replacement;

		bool is_used = false;    // In this frame
		bool is_skipped = false; // It can not be read
		GLuint painted[LastStage + 1] = {};
	};
}

namespace // Other files have a Model_t as well
{
	struct Model_t
	{
		std::vector<Picture_t> pictures;
		std::shared_ptr<const Shape_t> shape;
		int first_paint = FirstStage + 1; // The first stage for which the weapon needs paint
		bool is_unknown = false; // Nothing to paint on it
	};
}

struct Result_t
{
	std::shared_ptr<const Shape_t> shape;
	std::vector<Image_t> images;
};

struct Job_t
{
	std::future<Result_t> result;
	std::string model;
	GLuint source; // 0 if the picture is not needed any more
	int stage;
};

static BYTE *gClient;
static engine_studio_api_t *gStudio;
static decltype(&::glBindTexture) *gBind; // The pointer that the client uses

static decltype(&::glGetTexImage) glGetImage;
static decltype(&::glGetTexLevelParameteriv) glGetLevel;
static decltype(&::glGetTexParameteriv) glGetParameter;
static decltype(&::glGetIntegerv) glGetNumber;

static int(__fastcall *orgDrawLeft)(void *);

static decltype(&::glBindTexture) orgBind; // While a model is drawn

// They stay when the game closes, as threads can not be waited for at that time.
static auto &gModels = *new std::map<std::string, Model_t>;
static auto &gFree = *new std::vector<GLuint>;
static Job_t *gJobs[3]; // Limit concurrent texture work and temporary image memory.

static Model_t *gModel;
static const char *gName;
static std::string gCacheKey;
static int gStage;

static const mstudiotexture_t *Textures(const studiohdr_t *header)
{
	return reinterpret_cast<const mstudiotexture_t *>(reinterpret_cast<const byte *>(header) + header->textureindex);
}

// The engine puts its name for the picture in place of the offset.
static GLuint IdOf(const mstudiotexture_t &texture)
{
	return texture.index & 0xFFFF;
}

static void APIENTRY hkBind(GLenum target, GLuint id)
{
	if (target == GL_TEXTURE_2D)
	{
		for (auto &&picture : gModel->pictures)
		{
			if (picture.source != id)
				continue;

			picture.is_used = true;
			if (picture.painted[gStage])
				id = picture.painted[gStage];
			else if (gStage >= gModel->first_paint && gModel->shape &&
				gModel->shape->kinds[picture.texture] == TEXTURE_WEAPON)
			{
				// During initial preparation keep the nearest available finish.
				int best = LastStage;
				for (int stage = gModel->first_paint; stage <= LastStage; ++stage)
					if (picture.painted[stage] && abs(stage - gStage) < best)
					{
						id = picture.painted[stage];
						best = abs(stage - gStage);
					}
			}
			break;
		}
	}

	orgBind(target, id);
}

static void Forget(Model_t &model)
{
	for (auto &&picture : model.pictures)
	{
		for (auto id : picture.painted)
			if (id)
				gFree.push_back(id);
	}

	model = {};
}

// Fills the list of pictures, and starts again if the engine has loaded the model anew.
static void ReadPictures(Model_t &model, const studiohdr_t *header)
{
	const auto textures = Textures(header);
	size_t count = 0;

	for (auto &&picture : model.pictures)
	{
		if (picture.is_replacement)
			continue;

		count++;
		if (picture.texture >= header->numtextures || picture.source != IdOf(textures[picture.texture]))
		{
			Forget(model);
			count = 0;
			break;
		}
	}

	if (!count)
	{
		for (int i = 0; i < header->numtextures; i++)
			model.pictures.push_back({ IdOf(textures[i]), i, false });

		// The game has four pictures of the switchblade. Those that come after are
		// painted over the last one.
		if (strstr(gName, "switchblade") && !strstr(gName, "/w_"))
			model.first_paint = 5;
	}

	if (strstr(gName, "/w_"))
		return;

	for (auto &&replacement : c_replacements)
	{
		const auto id = *reinterpret_cast<const GLuint *>(gClient + replacement.id);
		if (!id)
			continue;

		auto it = std::find_if(model.pictures.begin(), model.pictures.end(), [&](const Picture_t &p) { return p.source == id; });

		if (it == model.pictures.end())
		{
			for (int i = 0; i < header->numtextures; i++)
			{
				if (strstr(textures[i].name, replacement.texture))
				{
					model.pictures.push_back({ id, i, true });
					break;
				}
			}
		}
		else if (!gClient[replacement.is_loaded])
		{
			// Other clothes, the game loads them when it draws the model.
			if (auto &painted = it->painted[LastStage])
			{
				gFree.push_back(painted);
				painted = 0;
			}
			it->is_skipped = false;

			for (auto job : gJobs)
				if (job && job->source == id)
					job->source = 0;
		}
	}
}

static void Upload(Picture_t &picture, int stage, const std::vector<Image_t> &images)
{
	static GLuint s_next = 0x4D5A0000; // Far away from the names of the engine, see gfx_texture.cpp

	auto &painted = picture.painted[stage];
	if (!painted)
	{
		if (gFree.empty())
			painted = s_next++;
		else
		{
			painted = gFree.back();
			gFree.pop_back();
		}
	}

	// Drawn in the same way as the original
	GLint value[4];
	gl.BindTexture(GL_TEXTURE_2D, picture.source);
	glGetParameter(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &value[0]);
	glGetParameter(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &value[1]);
	glGetParameter(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &value[2]);
	glGetParameter(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &value[3]);

	gl.BindTexture(GL_TEXTURE_2D, painted);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, value[0]);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, value[1]);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, value[2]);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, value[3]);

	for (size_t i = 0; i < images.size(); i++)
		gl.TexImage2D(GL_TEXTURE_2D, i, GL_RGBA, images[i].w, images[i].h, 0, GL_RGBA, GL_UNSIGNED_BYTE, images[i].pixels.data());
}

static void FinishJob(Job_t *&job)
{
	Result_t result = job->result.get();

	if (auto it = gModels.find(job->model); job->source && it != gModels.end())
	{
		Model_t &model = it->second;

		if (!result.shape)
			model.is_unknown = true;
		else
		{
			model.shape = result.shape;

			for (auto &&picture : model.pictures)
			{
				if (picture.source == job->source && !result.images.empty())
				{
					Upload(picture, job->stage, result.images);
				}
			}
		}
	}

	delete job;
	job = nullptr;
}

static bool StartJob(Job_t *&job, Picture_t &picture, int stage)
{
	Image_t source;
	gl.BindTexture(GL_TEXTURE_2D, picture.source);
	glGetLevel(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &source.w);
	glGetLevel(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &source.h);

	constexpr int Largest = 2048;
	if (source.w < 1 || source.h < 1 || source.w > Largest || source.h > Largest)
		return false;

	source.pixels.resize(source.w * source.h);
	glGetImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, source.pixels.data());

	// The engine can move the model at any time, so the thread gets its own copy.
	std::vector<uint8_t> model;
	if (!gModel->shape)
	{
		const auto header = static_cast<const studiohdr_t *>(gStudio->Mod_Extradata(gStudio->Mod_ForName(gName, 0)));
		const auto bytes = reinterpret_cast<const uint8_t *>(header);

		// The pictures come last in the file, and are not in the memory.
		model.assign(bytes, bytes + header->texturedataindex);
	}

	job = new Job_t{ {}, gCacheKey, picture.source, stage };
	job->result = std::async(std::launch::async, [model = std::move(model), shape = gModel->shape, source = std::move(source), name = std::string(gName), texture = picture.texture, stage]
	{
		Result_t result{ shape ? shape : ReadShape(model, name), {} };

		if (result.shape)
			result.images = Paint(*result.shape, texture, stage, source);

		return result;
	});

	return true;
}

void Blood::BeginModel(const char *model, bool is_left, int droppedStage)
{
	gModel = nullptr;

	if (!gBind || !model)
		return;

	gStage = droppedStage ? droppedStage : StageOf(model, is_left);
	if (!gStage && strstr(model, "v_sledgeshovel.mdl"))
		gStage = FirstStage;
	if (!gStage)
		return;

	const auto file = gStudio->Mod_ForName(model, 0);
	const auto header = file && file->type == mod_studio ? static_cast<const studiohdr_t *>(gStudio->Mod_Extradata(file)) : nullptr;

	if (!header || header->numtextures <= 0)
		return;

	// Several copies of the same pickup can be visible at different stages.
	gCacheKey = model;
	if (droppedStage)
		gCacheKey += "#" + std::to_string(droppedStage);
	auto &entry = gModels[gCacheKey];
	gName = model;
	ReadPictures(entry, header);

	for (auto &&picture : entry.pictures)
		picture.is_used = false;

	if (entry.is_unknown)
		return;

	gModel = &entry;
	orgBind = *gBind;
	*gBind = hkBind;
}

void Blood::EndModel()
{
	if (!gModel)
		return;

	*gBind = orgBind;

	// The selected stage has priority. Warm the remaining stages while the
	// weapon is in hand, including when it is clean. Pickups only need one.
	Picture_t *next = nullptr;
	int wanted = gStage;
	Job_t **slot = nullptr;
	for (auto &job : gJobs)
	{
		if (job && job->result.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			slot = &job;
			break;
		}
		if (!job)
			slot = &job;
	}
	if (!slot)
	{
		gModel = nullptr;
		return;
	}
	if (!*slot)
	{
		auto missing = [&](int stage, bool hands) -> Picture_t * {
			if (stage < gModel->first_paint && !(stage == FirstStage && strstr(gName, "sledgeshovel")))
				return nullptr;
			for (auto &picture : gModel->pictures)
			{
				if (!picture.is_used || picture.is_skipped || picture.painted[stage])
					continue;
				if (std::any_of(std::begin(gJobs), std::end(gJobs), [&](const Job_t *job) {
					return job && job->source == picture.source && job->stage == stage && job->model == gCacheKey;
				}))
					continue;
				const auto kind = gModel->shape ? gModel->shape->kinds[picture.texture] :
					KindOf(Textures(static_cast<const studiohdr_t *>(gStudio->Mod_Extradata(gStudio->Mod_ForName(gName, 0))))[picture.texture].name);
				if (kind == TEXTURE_WEAPON || (hands && gModel->shape && stage == LastStage))
					return &picture;
			}
			return nullptr;
		};
		next = missing(wanted, true);
		if (!next && IsOn() && !strstr(gName, "/w_"))
		{
			for (int stage : { 1, 2, 7, 3, 5, 4, 6 })
				if ((next = missing(stage, false)))
				{
					wanted = stage;
					break;
				}
			if (!next)
			{
				wanted = LastStage;
				next = missing(wanted, true);
			}
		}
		if (!next)
		{
			gModel = nullptr;
			return;
		}
	}

	GLint bound = 0, alignment[2] = { 4, 4 };
	glGetNumber(GL_TEXTURE_BINDING_2D, &bound);
	glGetNumber(GL_UNPACK_ALIGNMENT, &alignment[0]);
	glGetNumber(GL_PACK_ALIGNMENT, &alignment[1]);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
	gl.PixelStorei(GL_PACK_ALIGNMENT, 4);

	if (*slot)
		FinishJob(*slot);
	else if (!StartJob(*slot, *next, wanted))
		next->is_skipped = true;

	gl.PixelStorei(GL_UNPACK_ALIGNMENT, alignment[0]);
	gl.PixelStorei(GL_PACK_ALIGNMENT, alignment[1]);
	gl.BindTexture(GL_TEXTURE_2D, bound);

	gModel = nullptr;
}

// What the left hand holds is drawn by a function of its own, which is also used
// for things like the gas mask.
static int __fastcall hkDrawLeft(void *renderer)
{
	const bool is_weapon = *reinterpret_cast<const int *>(gClient + 0x5458B0) == 3;

	BeginModel(is_weapon ? reinterpret_cast<const char *>(gClient + 0x545870) : nullptr, true);
	// The left renderer resets framerate internally. Advance its animation clock.
	auto &start = *reinterpret_cast<float *>(gClient + 0x550654);
	const float saved = start;
	const float rate = is_weapon ? Weapons::LeftSwingRate() : 1.f;
	if (rate > 1)
		start -= (G::Engine.GetClientTime() - saved) * (rate - 1);
	const bool wiping = is_weapon && Blood::BeginWipe(true);
	const int result = orgDrawLeft(renderer);
	if (wiping)
		Blood::EndWipe();
	if (rate > 1)
		start = saved;
	EndModel();

	return result;
}

void Blood::Reset()
{
	for (auto &&[name, model] : gModels)
		Forget(model);

	gModels.clear();
	for (auto job : gJobs)
		if (job)
			job->source = 0;
}

bool Blood::InstallPictures()
{
	const auto lib = GetModuleHandleA("opengl32.dll");
	if (!lib || !U::Gfx::IsReady())
		return false;

	auto load = [&](auto &func, const char *name)
	{
		func = reinterpret_cast<std::remove_reference_t<decltype(func)>>(GetProcAddress(lib, name));
		return func != nullptr;
	};

	if (!load(glGetImage, "glGetTexImage") || !load(glGetLevel, "glGetTexLevelParameteriv") ||
		!load(glGetParameter, "glGetTexParameteriv") || !load(glGetNumber, "glGetIntegerv"))
		return false;

	const Fixes::Module client(M::GetClient());
	gClient = client.At<BYTE>(0);
	gStudio = client.At<engine_studio_api_t>(0x5457B0);

	if (!client.Hook(0x8C7E0, hkDrawLeft, &orgDrawLeft))
		return false;

	gBind = client.At<decltype(&::glBindTexture)>(0x1BE64C);
	return true;
}
