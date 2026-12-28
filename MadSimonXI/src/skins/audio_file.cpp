#include "audio_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

#include <Windows.h>
#include <initguid.h> // The names of the formats, without a library for them
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace fs = std::filesystem;

namespace
{
	constexpr int MOST_SECONDS = 15 * 60;

	struct Format_t
	{
		int channels = 0, rate = 0, bits = 0;
		bool is_float = false;
	};

	struct Sound_t
	{
		Format_t format;
		std::vector<BYTE> data;
		bool loops = false;
	};

	template <typename T>
	T At(const std::vector<BYTE> &data, size_t offset)
	{
		T value {};
		if (offset + sizeof(T) <= data.size())
			memcpy(&value, data.data() + offset, sizeof(T));
		return value;
	}

	std::vector<BYTE> ReadAll(const fs::path &file)
	{
		std::ifstream in(file, std::ios::binary | std::ios::ate);
		if (!in)
			return {};
		std::vector<BYTE> data(static_cast<size_t>(in.tellg()));
		in.seekg(0);
		in.read(reinterpret_cast<char *>(data.data()), data.size());
		return data;
	}

	// A WAV file, also one with more bits or channels than the engine knows
	bool ReadWave(const fs::path &file, Sound_t &sound, bool with_data)
	{
		const auto data = ReadAll(file);
		if (data.size() < 44 || memcmp(data.data(), "RIFF", 4) || memcmp(data.data() + 8, "WAVE", 4))
			return false;

		bool is_known = false, has_data = false;
		for (size_t at = 12; at + 8 <= data.size();)
		{
			const size_t start = at + 8, size = min(static_cast<size_t>(At<uint32_t>(data, at + 4)), data.size() - start);

			if (!memcmp(&data[at], "fmt ", 4) && size >= 16)
			{
				auto type = At<uint16_t>(data, start);
				if (type == WAVE_FORMAT_EXTENSIBLE)
					type = At<uint16_t>(data, start + 24);
				sound.format = { At<uint16_t>(data, start + 2), static_cast<int>(At<uint32_t>(data, start + 4)), At<uint16_t>(data, start + 14), type == WAVE_FORMAT_IEEE_FLOAT };
				const int bits = sound.format.bits;
				is_known = sound.format.channels && sound.format.rate >= 4000 && (type == WAVE_FORMAT_PCM ? bits == 8 || bits == 16 || bits == 24 || bits == 32 : type == WAVE_FORMAT_IEEE_FLOAT && bits == 32);
			}
			else if (!memcmp(&data[at], "data", 4))
			{
				has_data = size > 0;
				if (with_data)
					sound.data.assign(data.begin() + start, data.begin() + start + size);
			}
			else if (!memcmp(&data[at], "cue ", 4))
				sound.loops = true;

			at = start + size + (size & 1);
		}
		return is_known && has_data;
	}

	//
	// Everything else is read by Windows. Its libraries are only loaded when they are needed:
	// some editions do not have them.
	//
	std::string ReadOther(const fs::path &file, Sound_t &sound)
	{
		const auto platform = LoadLibraryExA("mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), reading = LoadLibraryExA("mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		const auto start = platform ? reinterpret_cast<decltype(&MFStartup)>(GetProcAddress(platform, "MFStartup")) : nullptr;
		const auto make_type = platform ? reinterpret_cast<decltype(&MFCreateMediaType)>(GetProcAddress(platform, "MFCreateMediaType")) : nullptr;
		const auto open = reading ? reinterpret_cast<decltype(&MFCreateSourceReaderFromURL)>(GetProcAddress(reading, "MFCreateSourceReaderFromURL")) : nullptr;
		if (!start || !make_type || !open || FAILED(start(MF_VERSION, MFSTARTUP_LITE)))
			return "needs the Media Feature Pack of Windows, or make it a WAV";

		constexpr DWORD AUDIO = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);

		IMFSourceReader *reader = nullptr;
		IMFMediaType *type = nullptr, *given = nullptr;
		std::string problem = "is in a format that Windows cannot play";

		if (SUCCEEDED(open(file.wstring().c_str(), nullptr, &reader)) && SUCCEEDED(make_type(&type)))
		{
			type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
			type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);

			UINT32 channels = 0, rate = 0, bits = 0;
			if (SUCCEEDED(reader->SetCurrentMediaType(AUDIO, nullptr, type)) && SUCCEEDED(reader->GetCurrentMediaType(AUDIO, &given))
				&& SUCCEEDED(given->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels)) && SUCCEEDED(given->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate))
				&& SUCCEEDED(given->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits)) && channels && rate && bits)
			{
				sound.format = { static_cast<int>(channels), static_cast<int>(rate), static_cast<int>(bits), false };
				const size_t most = static_cast<size_t>(channels) * rate * (bits / 8) * MOST_SECONDS;

				while (sound.data.size() < most)
				{
					DWORD flags = 0;
					IMFSample *sample = nullptr;
					if (FAILED(reader->ReadSample(AUDIO, 0, nullptr, &flags, nullptr, &sample)))
						break;

					IMFMediaBuffer *buffer = nullptr;
					if (sample && SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)))
					{
						BYTE *bytes = nullptr;
						DWORD size = 0;
						if (SUCCEEDED(buffer->Lock(&bytes, nullptr, &size)))
						{
							sound.data.insert(sound.data.end(), bytes, bytes + size);
							buffer->Unlock();
						}
						buffer->Release();
					}
					if (sample)
						sample->Release();
					if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))
						break;
				}
				if (!sound.data.empty())
					problem.clear();
			}
		}

		for (IUnknown *object : std::initializer_list<IUnknown *>{ given, type, reader })
			if (object)
				object->Release();
		return problem; // The libraries stay loaded, there may be more files.
	}

	// One value of one channel, from -1 to 1
	float Sample(const Sound_t &sound, size_t index)
	{
		const int size = sound.format.bits / 8;
		const BYTE *at = &sound.data[index * size];
		switch (size)
		{
		case 1: return (*at - 128) / 128.0f;
		case 2: return *reinterpret_cast<const int16_t *>(at) / 32768.0f;
		case 3: return static_cast<int32_t>(static_cast<uint32_t>(at[0]) << 8 | at[1] << 16 | static_cast<uint32_t>(at[2]) << 24) / 2147483648.0f;
		default: return sound.format.is_float ? *reinterpret_cast<const float *>(at) : *reinterpret_cast<const int32_t *>(at) / 2147483648.0f;
		}
	}

	void Put(std::ofstream &out, const char *name, uint32_t size)
	{
		out.write(name, 4);
		out.write(reinterpret_cast<const char *>(&size), 4);
	}
}

bool AudioFile::Loops(const fs::path &file)
{
	Sound_t sound;
	return ReadWave(file, sound, false) && sound.loops;
}

bool AudioFile::IsReady(const fs::path &file, const Wish_t &wish)
{
	if (wish.volume != 1.0f || wish.speed != 1.0f)
		return false;

	if (wish.is_music) // Another player that knows more of them
	{
		const auto type = file.extension().string();
		return !_stricmp(type.c_str(), ".mp3") || !_stricmp(type.c_str(), ".ogg") || !_stricmp(type.c_str(), ".wav");
	}

	Sound_t sound;
	if (!ReadWave(file, sound, false) || (wish.loops && !sound.loops))
		return false;

	const auto &format = sound.format;
	return format.channels == 1 && !format.is_float && (format.bits == 8 || format.bits == 16) && format.rate <= 48000;
}

std::string AudioFile::Convert(const fs::path &from, const fs::path &to, const Wish_t &wish)
{
	Sound_t sound;
	if (!ReadWave(from, sound, true))
	{
		sound = {};
		if (const auto problem = ReadOther(from, sound); !problem.empty())
			return problem;
	}

	const int channels = sound.format.channels, target_channels = wish.is_music ? min(channels, 2) : 1;
	const size_t frames = sound.data.size() / (sound.format.bits / 8) / channels;
	if (!frames)
		return "is empty";

	// Most sounds of the game have 22050. Short ones may be better, long ones would need too much memory.
	const float seconds = static_cast<float>(frames) / sound.format.rate / wish.speed;
	const int rate = wish.is_music || (seconds < 10.0f && sound.format.rate >= 44100) ? 44100 : 22050;
	const double step = static_cast<double>(sound.format.rate) * wish.speed / rate;
	const size_t count = max(static_cast<size_t>(frames / step), static_cast<size_t>(1));

	const auto mixed = [&](size_t frame, int channel)
	{
		if (target_channels == channels)
			return Sample(sound, frame * channels + channel);
		float sum = 0.0f;
		for (int i = 0; i < channels; i++)
			sum += Sample(sound, frame * channels + i);
		return sum / channels;
	};

	std::vector<int16_t> result(count * target_channels);
	for (size_t i = 0; i < count; i++)
	{
		// Going down, everything in between counts. Going up, the way from one to the next.
		const double at = i * step;
		const size_t first = min(static_cast<size_t>(at), frames - 1);
		for (int channel = 0; channel < target_channels; channel++)
		{
			float value;
			if (step > 1.0)
			{
				const size_t last = min(max(static_cast<size_t>(at + step), first + 1), frames);
				value = 0.0f;
				for (size_t k = first; k < last; k++)
					value += mixed(k, channel);
				value /= last - first;
			}
			else
			{
				const float part = static_cast<float>(at - first);
				value = mixed(first, channel) * (1.0f - part) + mixed(min(first + 1, frames - 1), channel) * part;
			}
			result[i * target_channels + channel] = static_cast<int16_t>(std::clamp(value * wish.volume, -1.0f, 1.0f) * 32767.0f);
		}
	}

	// Under another name first, so nobody sees half of a file.
	const fs::path half = to.wstring() + L".part";
	{
		std::ofstream out(half, std::ios::binary);
		const uint32_t size = static_cast<uint32_t>(result.size() * 2);
		const uint16_t format[] = { WAVE_FORMAT_PCM, static_cast<uint16_t>(target_channels) };
		const uint32_t rates[] = { static_cast<uint32_t>(rate), static_cast<uint32_t>(rate * target_channels * 2) };
		const uint16_t sizes[] = { static_cast<uint16_t>(target_channels * 2), 16 };

		Put(out, "RIFF", 4 + 24 + 8 + size + (wish.loops ? 36 : 0));
		out.write("WAVE", 4);
		Put(out, "fmt ", 16);
		out.write(reinterpret_cast<const char *>(format), sizeof(format));
		out.write(reinterpret_cast<const char *>(rates), sizeof(rates));
		out.write(reinterpret_cast<const char *>(sizes), sizeof(sizes));
		Put(out, "data", size);
		out.write(reinterpret_cast<const char *>(result.data()), size);
		if (wish.loops) // From the beginning
		{
			Put(out, "cue ", 28);
			const uint32_t cue[] = { 1, 1, 0, 0x61746164 /* data */, 0, 0, 0 };
			out.write(reinterpret_cast<const char *>(cue), sizeof(cue));
		}
		if (!out)
			return "could not be written into madsimon/cache";
	}

	std::error_code error;
	fs::rename(half, to, error);
	return error ? "could not be written into madsimon/cache" : "";
}
