#pragma once

#include <string>

//
// smn_session_log: one line for each thing that happens, like maps, cutscenes, chaos events,
// deaths, warnings and changed options. With it a bug can be found from "it was around ten past six".
// Nothing is measured for it, and another thread writes the file. tools/log.py reads it.
//
namespace Session
{
	extern void Register();
	extern void Update(); // Every frame of play
	extern void Draw();
	extern void End(); // The game is closed

	// The same order as c_kinds
	enum Kind_t { MAP, EVENT, SCENE, SCREEN, HAND, HURT, DEATH, OPTION, MINUTE, HITCH, GAME, WARN, MARK, PICTURE, END };
	extern void Note(Kind_t kind, const char *format, ...);
	extern void OnConsole(const char *text); // Keeps what sounds like a problem
	extern void Mark(const char *words); // "Something is wrong here": a picture and all that is known

	extern std::string Place(); // The map, where Simon stands and where he looks

	extern bool ProcessKey(unsigned key);
}
