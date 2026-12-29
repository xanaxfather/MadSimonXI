#pragma once

#include <vector>

#include "core/global.hpp"

//
// Where the faces of the game and of the skin packs have their eyes, see glowing_eyes.cpp.
//
// A face is known by the shape of its head (FaceShape), not by the name of the file: a pack has other
// faces under the same name, one file can hold several, and .skin files draw on the shape of the game.
//
namespace Eyes
{
	struct Face_t
	{
		unsigned long long shape;
		BYTE color[3];
		Vector ahead; // Where it looks, from the head bone like the eyes
		std::vector<Vector> eyes;
	};

	inline const std::vector<Face_t> c_faces = {
		{ 0x8e79354447aeec29, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 3.93f, 2.12f, 2.18f }, { 3.84f, 2.67f, -0.01f } } }, // slower3
		{ 0x6fa1972bb3908301, { 255, 190, 90 }, { -0.13f, 0.99f, 0.05f }, { { 3.92f, 3.42f, -0.74f } } }, // slower2
		{ 0x40bb4b33fd5769a6, { 255, 190, 90 }, { -0.13f, 0.99f, 0.05f }, { { 2.71f, 3.53f, -0.98f }, { 1.94f, 3.11f, 2.54f } } }, // slower2
		{ 0x7dd7523b98d799f5, { 225, 245, 215 }, { -0.13f, 0.99f, 0.05f }, { { 3.82f, 3.27f, -1.03f }, { 3.76f, 3.14f, 2.25f } } }, // slower2
		{ 0x8ee869e06d348e10, { 255, 120, 90 }, { 0.01f, 1.00f, 0.08f }, { { 2.26f, -1.86f, 7.97f }, { 2.20f, -1.05f, 6.43f }, { 2.13f, -0.65f, 4.87f }, { 3.96f, 3.51f, 2.06f }, { 5.18f, 3.72f, 0.58f }, { 3.84f, 3.59f, -0.66f }, { 4.72f, 2.72f, -2.21f }, { 3.54f, 3.41f, -3.71f } } }, // slowerno
		{ 0x4ba1a867e99b1a1c, { 225, 245, 215 }, { -0.00f, 0.88f, 0.47f }, { { -2.30f, 5.29f, 5.03f }, { 1.65f, 5.39f, 5.08f } } }, // faster
		{ 0xb39cdfc6faf9a0cd, { 255, 205, 130 }, { 0.33f, 0.92f, 0.21f }, { { 7.07f, 4.02f, 1.61f }, { 6.47f, 3.80f, -1.68f } } }, // sawrunner, afterhours/sawrunner
		{ 0x4e97a55de2e6b1f6, { 225, 245, 215 }, { 0.22f, -0.87f, 0.43f }, { { 4.17f, -6.63f, 15.28f }, { -1.45f, -7.41f, 15.45f } } }, // taller
		{ 0x7396a2ea1b3fa60f, { 235, 240, 255 }, { 0.14f, 0.90f, 0.42f }, { { 3.63f, 3.01f, 2.36f }, { 4.44f, 3.30f, -1.46f } } }, // krypande
		{ 0xcceb721bebc14e01, { 225, 245, 215 }, { 0.14f, 0.90f, 0.42f }, { { 4.16f, 5.56f, -1.68f }, { 2.01f, 4.72f, -3.81f } } }, // krypandenej
		{ 0x9d4cc7d3aef40a78, { 235, 240, 255 }, { -0.41f, 0.75f, 0.52f }, { { -3.53f, 2.85f, 1.52f }, { -0.49f, 4.67f, 1.53f } } }, // children
		{ 0x77ff80338dec1eea, { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -6.51f, 0.35f, 7.15f }, { -6.18f, 3.77f, 4.92f } } }, // citalopram, afterhours/citalopram
		{ 0x37391b4bcd35e52b, { 225, 245, 215 }, { 0.04f, -0.96f, -0.28f }, { { 2.49f, -8.64f, -0.05f }, { 0.24f, -8.87f, -0.03f } } }, // faceless3, arielkruger/faceless3
		{ 0xd4c176235e2416ef, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.65f, -1.72f, 7.06f }, { 1.62f, -1.54f, 6.74f } } }, // sewmo
		{ 0x78e230ab68bdd436, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.65f, -1.72f, 7.06f }, { 1.62f, -1.54f, 6.74f } } }, // sewmo
		{ 0x428c60e43a9fe539, { 200, 225, 255 }, { -0.00f, -1.00f, -0.03f }, { { 1.81f, -6.77f, 3.20f }, { -2.01f, -6.70f, 3.20f } } }, // doctor_boss
		{ 0xe5ce24088a4cb581, { 225, 245, 215 }, { 0.00f, 0.95f, 0.30f }, { { -2.07f, 6.35f, 4.42f }, { 2.47f, 6.29f, 4.41f } } }, // chainsawguy, afterhours/chainsawguy, arielkruger/chainsawguy
		{ 0xbfaf8edcdce0b203, { 225, 245, 215 }, { -0.00f, -0.00f, 1.00f }, { { 1.87f, 1.59f, 3.64f }, { -1.38f, 1.59f, 3.54f } } }, // hookedhead
		{ 0x569f652aca0a1e67, { 225, 245, 215 }, { -1.00f, 0.08f, -0.03f }, { { -7.15f, -1.86f, 5.11f }, { -7.33f, 0.85f, 5.49f } } }, // dreamer, arielkruger/dreamer_scare
		{ 0xfaf461b33573b80e, { 225, 245, 215 }, { 0.20f, 0.98f, 0.00f }, { { 8.65f, 3.59f, 1.69f }, { 8.68f, 3.75f, -0.90f } } }, // david_monster
		{ 0xe6ef0b05e4e6cc54, { 255, 205, 130 }, { 0.33f, 0.92f, 0.21f }, { { 0.88f, 5.28f, 2.83f }, { -0.12f, 5.59f, -0.36f } } }, // duorunner
		{ 0x277727dc3b03241c, { 255, 90, 60 }, { 0.01f, 1.00f, 0.08f }, { { 2.27f, -1.86f, 7.95f }, { 2.21f, -1.04f, 6.42f }, { 2.14f, -0.60f, 4.85f }, { 3.97f, 3.51f, 2.05f }, { 5.18f, 3.72f, 0.57f }, { 3.85f, 3.59f, -0.67f }, { 4.73f, 2.69f, -2.22f }, { 3.55f, 3.41f, -3.71f } } }, // slowerno_boss
		{ 0xa336692837597ceb, { 225, 245, 215 }, { 0.59f, -0.73f, 0.35f }, { { 4.70f, -2.90f, 3.68f }, { 2.07f, -5.09f, 3.77f } } }, // arielkruger/chainsawguy2, chainsawguy2
		{ 0x7804d935f5a0147c, { 235, 240, 255 }, { -0.41f, 0.75f, 0.52f }, { { -3.03f, 3.14f, 1.58f }, { -0.01f, 4.80f, 1.99f } } }, // arielkruger/children
		{ 0x559e0dbcf1a66012, { 225, 245, 215 }, { -0.41f, 0.75f, 0.52f }, { { -2.92f, 3.31f, 1.45f }, { -0.60f, 4.45f, 1.38f } } }, // arielkruger/children
		{ 0x64ad5510b8fff062, { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -5.48f, -3.14f, 5.28f }, { -5.53f, 0.64f, 5.62f } } }, // arielkruger/citalopram
		{ 0x6dcf7c35b2801342, { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -6.00f, 0.85f, 6.53f }, { -6.42f, 3.36f, 4.31f } } }, // arielkruger/citalopram2
		{ 0xea4a1f09f87784d2, { 225, 245, 215 }, { 0.00f, 0.95f, 0.30f }, { { -1.33f, 7.15f, 5.26f }, { 1.88f, 6.77f, 4.81f } } }, // arielkruger/craig, lostecho/craig
		{ 0xeb1b26a961ae3ffa, { 225, 245, 215 }, { 0.00f, 0.95f, 0.30f }, { { -1.33f, 7.15f, 5.27f }, { 1.87f, 6.77f, 4.81f } } }, // arielkruger/craig2
		{ 0x0ae722f9252b96dd, { 225, 245, 215 }, { -0.97f, -0.23f, -0.04f }, { { -6.83f, -3.50f, 0.56f }, { -7.21f, -0.75f, 1.47f } } }, // arielkruger/crazywoman
		{ 0xd0d8ee8fb70ff18c, { 225, 245, 215 }, { -0.97f, -0.23f, -0.04f }, { { -6.83f, -3.50f, 0.56f }, { -7.22f, -0.75f, 1.47f } } }, // arielkruger/crazywoman
		{ 0x9ee32d65e0e8cfa5, { 225, 245, 215 }, { 0.70f, -0.70f, 0.13f }, { { 5.19f, -2.30f, 4.00f }, { 2.20f, -5.26f, 4.31f } } }, // arielkruger/cutscene/chainsawguy4
		{ 0xc918dfa48d2a3d0c, { 225, 245, 215 }, { 0.37f, -0.88f, 0.31f }, { { 3.89f, -4.32f, 4.78f }, { 0.47f, -5.66f, 4.66f } } }, // arielkruger/cutscene/chainsawguy6
		{ 0x738efc766c5daf23, { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -4.65f, -2.42f, 5.61f }, { -6.06f, 0.84f, 5.51f } } }, // arielkruger/dreamer
		{ 0xb835760188bb0a06, { 225, 245, 215 }, { 0.04f, -0.96f, -0.28f }, { { 1.32f, -2.52f, 4.39f }, { -1.59f, -2.53f, 4.36f } } }, // arielkruger/faceless4
		{ 0x804cb25b97ce748f, { 225, 245, 215 }, { -0.00f, 0.88f, 0.47f }, { { -1.46f, 4.26f, 3.22f }, { 1.32f, 3.77f, 3.20f } } }, // arielkruger/faster, arielkruger/faster3
		{ 0x39756d3191c70d35, { 225, 245, 215 }, { -0.00f, 0.88f, 0.47f }, { { -1.65f, 5.32f, 4.75f }, { 1.40f, 5.26f, 4.81f } } }, // arielkruger/faster4
		{ 0xe52eac40c22a6877, { 225, 245, 215 }, { 0.14f, 0.90f, 0.42f }, { { 3.50f, 2.86f, 2.65f }, { 3.63f, 3.25f, -1.03f } } }, // arielkruger/krypande
		{ 0x5d7299fb61587f7c, { 225, 245, 215 }, { 0.14f, 0.90f, 0.42f }, { { 4.01f, 5.32f, -1.78f }, { 1.91f, 5.09f, -3.31f } } }, // arielkruger/krypandenej, arielkruger/slower2, arielkruger/tenslower4
		{ 0xd579bede6ab0dba1, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 5.92f, 3.40f, 2.22f }, { 5.49f, 3.54f, -1.48f } } }, // arielkruger/psycho, arielkruger/slower2
		{ 0xa3aec22b06dbcf52, { 255, 190, 90 }, { 0.01f, 1.00f, 0.08f }, { { 3.75f, 3.31f, -0.80f } } }, // arielkruger/psycho
		{ 0xac0128ade721fc6f, { 235, 240, 255 }, { 0.14f, 0.90f, 0.42f }, { { 4.09f, 3.33f, 2.02f }, { 4.37f, 3.47f, -0.77f } } }, // arielkruger/psycho4, arielkruger/slower, arielkruger/sloweraxe and more
		{ 0xc6673e73b56f526e, { 255, 190, 90 }, { 0.14f, 0.90f, 0.42f }, { { 4.00f, 3.12f, 2.41f }, { 3.76f, 3.30f, -0.90f } } }, // arielkruger/psycho4, arielkruger/slower, arielkruger/slowercrawler and more
		{ 0xa0be30b45229ab0a, { 255, 190, 90 }, { 0.14f, 0.90f, 0.42f }, { { 4.15f, 3.42f, 1.72f }, { 4.12f, 3.41f, -0.84f } } }, // arielkruger/psycho4, arielkruger/slower, arielkruger/slowercrawler and more
		{ 0x097de198bae5e9c8, { 235, 240, 255 }, { -0.97f, -0.24f, -0.05f }, { { -6.24f, -3.55f, -0.18f }, { -6.22f, 0.21f, -0.02f } } }, // arielkruger/runningcrazy, arielkruger/runningcrazy3
		{ 0x66ffd737265bda49, { 225, 245, 215 }, { 0.19f, 0.98f, 0.00f }, { { 2.47f, 7.33f, 3.79f }, { 2.93f, 6.98f, 0.88f } } }, // arielkruger/sawcrazy, arielkruger/sawcrazy2, arielkruger/sawcrazy3 and more
		{ 0xdeffcab5de63e4eb, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 3.72f, 3.13f, 2.01f }, { 3.54f, 3.49f, -0.67f } } }, // arielkruger/sawpsycho, arielkruger/sawpsycho2
		{ 0x7f2c5162430388bf, { 225, 245, 215 }, { 0.37f, 0.93f, -0.06f }, { { -1.73f, 6.04f, 2.25f }, { -1.85f, 6.18f, -0.63f } } }, // arielkruger/sawrunner2
		{ 0xa959b582112811a8, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 6.90f, 4.05f, 1.67f }, { 6.49f, 3.79f, -1.69f } } }, // arielkruger/sawrunner3
		{ 0x997dc4b369033876, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.33f, -1.64f, 6.80f }, { 1.95f, -1.67f, 6.40f } } }, // arielkruger/sewmo
		{ 0x106fea80d33afaf5, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.33f, -1.64f, 6.80f }, { 1.95f, -1.67f, 6.40f } } }, // arielkruger/sewmo
		{ 0x720fa6d6837e76be, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.33f, -1.64f, 6.80f }, { 1.95f, -1.67f, 6.40f } } }, // arielkruger/sewmo
		{ 0x1e1eedde07076ee1, { 225, 245, 215 }, { 0.11f, -0.02f, 0.99f }, { { -1.33f, -1.64f, 6.80f }, { 1.95f, -1.67f, 6.40f } } }, // arielkruger/sewmo
		{ 0x57504eda104355db, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 5.20f, 2.00f, 1.99f }, { 5.08f, 2.02f, -0.82f } } }, // arielkruger/slower2, arielkruger/slower3
		{ 0x74c6a352a58c234d, { 235, 240, 255 }, { 0.01f, 1.00f, 0.08f }, { { 5.11f, 1.65f, 1.75f }, { 4.87f, 2.17f, -1.34f } } }, // arielkruger/slower3
		{ 0x9d432eb318c5fbed, { 225, 245, 215 }, { 0.37f, 0.93f, -0.06f }, { { 3.93f, 3.17f, 2.17f }, { 4.11f, 3.36f, -1.07f } } }, // arielkruger/sloweraxe
		{ 0x2214285f88fd11d1, { 225, 245, 215 }, { 0.37f, 0.93f, -0.06f }, { { 4.16f, 3.39f, 1.83f }, { 4.08f, 3.39f, -1.06f } } }, // arielkruger/sloweraxe
		{ 0xe32527ec490bf240, { 235, 240, 255 }, { 0.37f, 0.93f, -0.06f }, { { 4.11f, 3.38f, 1.79f }, { 4.07f, 3.35f, -1.14f } } }, // arielkruger/slowerhammer
		{ 0x98adf0c8b383afe8, { 235, 240, 255 }, { 0.04f, -0.96f, -0.28f }, { { 1.45f, -4.52f, 3.05f }, { -1.71f, -4.29f, 2.82f } } }, // arielkruger/slowermad
		{ 0x5742a64ec2cca9f0, { 225, 245, 215 }, { 0.01f, 1.00f, 0.08f }, { { 2.22f, 3.35f, -2.82f }, { 3.76f, 3.11f, -1.26f }, { 3.89f, 3.27f, 1.78f }, { 2.19f, -0.94f, 4.73f }, { 1.48f, -1.13f, 7.20f } } }, // arielkruger/slowerno
		{ 0x40384b09bb12877f, { 235, 240, 255 }, { 0.01f, 1.00f, 0.08f }, { { 2.20f, 3.43f, -3.14f }, { 3.92f, 3.18f, -1.26f }, { 3.89f, 3.27f, 1.78f }, { 2.27f, -0.98f, 4.64f }, { 0.83f, -0.89f, 7.17f } } }, // arielkruger/slowerno
		{ 0xfbcb1e6d19cdc489, { 225, 245, 215 }, { 0.61f, 0.71f, 0.36f }, { { 3.62f, 3.29f, 1.76f }, { 4.52f, 3.51f, -0.28f } } }, // arielkruger/suicider, arielkruger/suicider2
		{ 0xecedfc7bda0ac56d, { 225, 245, 215 }, { 0.61f, 0.71f, 0.36f }, { { 4.00f, 2.19f, 1.99f }, { 4.33f, 2.33f, -0.48f } } }, // arielkruger/suicider
		{ 0xeb2e368e310eb08c, { 255, 190, 90 }, { 0.61f, 0.71f, 0.36f }, { { 3.59f, 3.11f, 2.19f }, { 5.15f, 3.06f, -0.75f } } }, // arielkruger/suicider3
		{ 0xc2e009a3af49eafc, { 225, 245, 215 }, { 0.22f, -0.87f, 0.43f }, { { 3.69f, -6.25f, 13.89f }, { -1.19f, -6.96f, 13.66f } } }, // arielkruger/taller, arielkruger/taller2
		{ 0x2030930a908bc264, { 225, 245, 215 }, { 0.04f, -0.96f, -0.28f }, { { 1.20f, -2.57f, 4.56f }, { -1.29f, -2.67f, 4.51f } } }, // arielkruger/tenslower
		{ 0xfcdbdcdcabec3366, { 225, 245, 215 }, { -0.65f, -0.75f, -0.13f }, { { 2.13f, -2.37f, 4.54f }, { -1.30f, -1.56f, 5.79f } } }, // arielkruger/tenslower2
		{ 0x18f6b2a594641e78, { 225, 245, 215 }, { -0.32f, 0.93f, 0.17f }, { { 3.62f, 3.01f, 2.34f }, { 4.23f, 3.28f, -1.23f } } }, // arielkruger/tenslower4
		{ 0xb4b95029ee9c0825, { 235, 240, 255 }, { -0.97f, -0.23f, -0.04f }, { { -6.82f, -3.50f, 0.49f }, { -7.22f, -0.75f, 1.34f } } }, // crazywoman
		{ 0xa50467f354097e70, { 235, 240, 255 }, { -0.97f, -0.23f, -0.04f }, { { -6.82f, -3.50f, 0.49f }, { -7.23f, -0.76f, 1.34f } } }, // crazywoman
		{ 0xa35543ce25b8c95a, { 235, 240, 255 }, { -0.97f, -0.24f, -0.05f }, { { -5.88f, -3.21f, -0.52f }, { -7.33f, -0.80f, 0.11f } } }, // runningcrazy
		{ 0x5d2a808ea2d53dcd, { 235, 240, 255 }, { 0.19f, 0.98f, 0.00f }, { { 2.27f, 7.05f, 3.67f }, { 3.23f, 7.19f, 1.08f } } }, // sawcrazy
		{ 0x49a58a402b8e4501, { 225, 245, 215 }, { 0.37f, 0.93f, -0.06f }, { { 3.62f, 3.36f, 1.72f }, { 3.71f, 3.27f, -0.99f } } }, // slower
		{ 0xdc2c2b307473c64c, { 225, 245, 215 }, { 0.37f, 0.93f, -0.06f }, { { 4.08f, 3.39f, 1.79f }, { 4.13f, 3.34f, -1.22f } } }, // slower
		{ 0xb2f22e8d48d716bf, { 255, 190, 90 }, { 0.37f, 0.93f, -0.06f }, { { 3.97f, 3.33f, 1.82f }, { 4.10f, 3.41f, -0.94f } } }, // slower
		{ 0xe84d3ec38df8e768, { 225, 245, 215 }, { 0.61f, 0.71f, 0.36f }, { { 1.22f, 4.25f, 1.06f }, { 4.29f, 4.27f, -0.69f } } }, // suicider
		{ 0x5d96dd89cdb97e2c, { 225, 245, 215 }, { -0.00f, 0.88f, 0.47f }, { { -1.46f, 4.26f, 3.22f }, { 1.33f, 3.77f, 3.20f } } }, // faster3
		{ 0x0d268a9306320b13, { 225, 245, 215 }, { -0.97f, -0.24f, -0.05f }, { { -4.03f, -2.40f, 5.36f }, { -5.53f, 0.77f, 5.25f } } }, // lostecho/dreamercrazy
		{ 0xe8d4ae7a81ba5e05, { 235, 240, 255 }, { 0.37f, 0.93f, -0.06f }, { { 3.58f, 3.16f, 2.00f } } }, // lostecho/patrick
		{ 0xfcc87e5d4c68b169, { 225, 245, 215 }, { 0.04f, 0.90f, 0.43f }, { { -1.42f, 4.43f, 4.65f }, { 1.24f, 4.39f, 4.74f } } }, // lostecho/sicksuicider
		{ 0x5cef76b084db7f44, { 225, 245, 215 }, { 0.04f, 0.90f, 0.43f }, { { -1.46f, 4.40f, 4.72f }, { 1.28f, 4.35f, 4.81f } } }, // lostecho/sicksuicider
	};
}
