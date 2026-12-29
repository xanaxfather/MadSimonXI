#pragma once

// The 3D menu of the game and its pages, also as goals of the menu of the engine
namespace MainMenu
{
	enum Page { PAGE_NONE, PAGE_STATISTICS, PAGE_UNLOCKABLES };

	extern void Register();
	extern bool Install();
	extern void Frame();

	extern void *Menu();        // Null anywhere else than in the 3D menu
	extern void *Unlockables(); // The page of the game, null while it is closed
	extern void CloseUnlockables();
	extern bool CloseBook(); // The hint pages, back to the page before. False while they are closed.
	extern bool IsWaiting(Page page); // True once, when the 3D menu is there and "page" shall open
}
