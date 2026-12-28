#pragma once

//
// smn_session_log: one line for each thing that happens, like maps, cutscenes, chaos events,
// deaths and changed options. With it a bug can be found from "it was around ten past six".
// Nothing is measured for it, and another thread writes the file.
//
namespace Session
{
	extern void Register();
	extern void Update(); // Every frame of play
	extern void Draw();

	extern void Note(const char *format, ...);
	extern void Mark(const char *words); // "Something is wrong here": a picture and all that is known

	extern bool ProcessKey(unsigned key);
}
