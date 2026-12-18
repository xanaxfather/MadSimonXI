[← Back to the README](../README.md)

# Development

## Building

You need **Visual Studio** with the C++ desktop workload. The project is set to the 2022 toolset (v143). With a newer one, right-click the solution and choose **Retarget solution**; v145 is known to work.

1. Open `msvc/Cry of Fear.sln`.
2. Choose **Release** and **x86**.
3. Build. The result is `msvc/bin/Release/Win32/CrashRpt.dll`.

## Source

Everything is in `MadSimonX/src`:

| Folder | Contents |
|---|---|
| `core` | Start, hooks, addresses of the game, frame rate and vertical sync, max quality |
| `common` | Menu, console commands, positions, saved settings, viewer, entity tools, event log |
| `chaos` | Chaos mode. `chaos.cpp` runs it, each `events_*.cpp` holds one or more categories. |
| `utils` | Drawing, memory, entities and the list for the spawn menu (`catalog.cpp`) |

`MadSimonX/vendor` has the third-party code.

## Adding an event

Add an entry to the `events_*.cpp` file that fits. It has an id, a name, a category, its length in seconds, flags, a list of variations, and a function that runs every frame. What it sets for a frame is gone when it ends.

Try it with `smn_chaos_event <id> [variation]`.

## Game version

The tool uses fixed addresses of one build of `hw.dll`, `hl.dll` and `client.dll`. It stays inactive with any other. After a game update the addresses in `core/global.cpp` have to be found again.
