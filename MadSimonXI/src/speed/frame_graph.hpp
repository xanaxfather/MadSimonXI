#pragma once

// The panel with the frame times
namespace Graph
{
	extern void Register();
	extern bool IsOn();
	extern void AddFrame(); // After every picture
	extern void Draw();
}
