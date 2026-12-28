#pragma once

#include <Windows.h>

#include <array>
#include <cmath>

constexpr int RATE = 22050; // What the engine mixes at with "hisound 1", its default

// How much of the old value a filter with this limit takes over from the new one
inline float Dull(float hertz)
{
	return 1.0f - expf(-6.2832f * hertz / RATE);
}

// The sound that stays in a room after the first echoes: eight delays that feed each
// other, and get quieter and duller each time.
class Room
{
public:
	void Set(float seconds, float brightness)
	{
		mSeconds += (seconds - mSeconds) * 0.35f;
		mDull = Dull(brightness);

		float kept = 0.0f;
		for (size_t i = 0; i < LINES; i++)
		{
			mKeep[i] = powf(0.001f, LENGTHS[i] / (max(0.05f, mSeconds) * RATE));
			kept += mKeep[i] * mKeep[i] / LINES;
		}

		// Equally loud for each length. How loud it should be is up to the sender.
		mLevel = sqrtf(1.0f - kept);
	}

	void Mix(const float *in, float *left, float *right, int count)
	{
		float loudest = 0.0f;

		for (int n = 0; n < count; n++)
		{
			float input = Smear(mSmear1, mAt1, in[n]);
			input = Smear(mSmear2, mAt2, input);
			loudest = max(loudest, fabsf(in[n]));

			float out[LINES], sum = 0.0f;
			for (size_t i = 0; i < LINES; i++)
			{
				mLow[i] += (mLines[i][mAt[i]] - mLow[i]) * mDull;
				out[i] = mLow[i] * mKeep[i];
				sum += out[i];
			}

			sum *= 2.0f / LINES;
			for (size_t i = 0; i < LINES; i++)
			{
				mLines[i][mAt[i]] = out[i] - sum + (i & 1 ? -input : input);
				if (++mAt[i] >= LENGTHS[i])
					mAt[i] = 0;
			}

			const float l = (out[0] + out[1] + out[2] - out[3] + out[4] - out[5] - out[6] + out[7]) * 0.5f * mLevel;
			const float r = (out[0] - out[1] + out[2] + out[3] - out[4] - out[5] + out[6] + out[7]) * 0.5f * mLevel;
			loudest = max(loudest, max(fabsf(l), fabsf(r)));
			left[n] += l;
			right[n] += r;
		}

		// Costs nothing while it is quiet.
		mQuiet = loudest < 0.5f ? mQuiet + count : 0;
		if (mQuiet > RATE / 4)
			Clear();
	}

	bool IsRinging() const { return mIsRinging; }
	void Wake() { mIsRinging = true; mQuiet = 0; }

	void Clear()
	{
		for (auto &line : mLines)
			line.fill(0.0f);
		mLow.fill(0.0f);
		mSmear1.fill(0.0f);
		mSmear2.fill(0.0f);
		mIsRinging = false;
	}

private:
	static constexpr size_t LINES = 8;
	static constexpr int LENGTHS[LINES] = { 601, 683, 787, 877, 971, 1087, 1187, 1307 };

	template <size_t N>
	static float Smear(std::array<float, N> &line, size_t &at, float value)
	{
		const float old = line[at];
		line[at] = value + old * 0.6f;
		const float out = old - line[at] * 0.6f;
		at = at + 1 < N ? at + 1 : 0;
		return out;
	}

	std::array<std::array<float, 1307>, LINES> mLines = {};
	std::array<float, LINES> mLow = {}, mKeep = {};
	std::array<int, LINES> mAt = {};
	std::array<float, 113> mSmear1 = {};
	std::array<float, 337> mSmear2 = {};
	size_t mAt1 = 0, mAt2 = 0;
	float mSeconds = 0.4f, mDull = 0.5f, mLevel = 0.0f;
	int mQuiet = 0;
	bool mIsRinging = false;
};
