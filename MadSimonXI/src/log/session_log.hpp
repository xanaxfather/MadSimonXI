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
	extern void Frame(); // Every frame, also in the main menu
	extern void Update(); // Every frame of play
	extern void Draw();
	extern void End(); // The game is closed

	// The same order as c_kinds
	enum Kind_t { MAP, EVENT, SCENE, SCREEN, HAND, HURT, DEATH, OPTION, MINUTE, HITCH, GAME, WARN, MARK, PICTURE, END, BOT, TRIGGER, SAVE };
	extern void Note(Kind_t kind, const char *format, ...);
	extern void OnConsole(const char *text); // Keeps what sounds like a problem
	extern bool SoundsBad(const char *text);
	extern void Detail(Kind_t kind, const char *format, ...); // Too many for the session log, so they have a file of their own
	extern void OnTrigger(const char *what, const char *target, const char *how, const char *by, const char *who);
	extern void OnHidden(const char *text); // A problem that the game found, and only tells its developers
	extern void OnMap(const char *name, int count); // It is loaded
	extern void OnLeave(); // To another map
	extern void BeforeSave();
	extern void OnSave(const char *name, bool is_done);
	extern void OnLoad(const char *name); // Before it happens
	extern void Mark(const char *words); // "Something is wrong here": a picture and all that is known

	extern unsigned FreeMegabytes();
	extern std::string Head(); // The build, the computer and the options
	extern std::string Place(); // The map, where Simon stands and where he looks

	extern bool ProcessKey(unsigned key);
}
