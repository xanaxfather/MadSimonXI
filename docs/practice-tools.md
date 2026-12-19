[← Back to the README](../README.md)

# Practice tools

All of this is in the [menu](menu.md), too.

## Positions

Every map has 10 slots of its own.

| Command | What it does |
|---|---|
| `smn_savepos [1-10]` | Saves your position, view angles and speed. Every map has its own 10 slots, kept in `cryoffear\madsimon_positions.txt`. |
| `smn_loadpos [1-10]` | Returns to a saved position. |

## Triggers and hitboxes

| Command | What it does |
|---|---|
| `smn_show_triggers` | Draws trigger volumes with their names and targets. Gray ones are switched off or already used. |
| `smn_show_hitboxes` | Draws hitboxes, colored by body part, and the collision box in white. They follow the model in every frame. |
| `smn_show_xray` | Draws both through walls. |
| `smn_show_distance` | How far they are drawn. Default is `1500`. |

Triggers are drawn as boxes, so one with an unusual shape looks bigger than it is.

## Entities

These work on the selected entity, or on the one you are looking at. Triggers can be picked while they are drawn.

| Command | What it does |
|---|---|
| `smn_inspect` | Shows the entity's names, target, model, health, flags and other properties. |
| `ent_select [index]` | Selects the entity you are looking at, or the one with this index. Use it again to clear the selection. |
| `ent_move <x> <y> <z>` | Moves the entity by this much. |
| `ent_rotate <pitch> <yaw> <roll>` | Turns the entity by this much. A living monster turns back on its own unless it is frozen. |
| `ent_here` | Puts the selected entity where you are looking. |
| `ent_grab` | Carries the entity in front of you until used again. |
| `ent_freeze` | Freezes or unfreezes the entity. |
| `ent_unfreeze_all` | Unfreezes everything. Use it before saving the game, or frozen entities stay frozen in that save. |

## Event log

| Command | What it does |
|---|---|
| `smn_eventlog` | `1` shows fired targets, touched triggers, spawns, removals, damage and deaths on the screen. `2` also prints them to the console. |
| `smn_eventlog_filter` | Only logs lines that contain this text, for example `fire` or `monster_`. |
| `smn_eventlog_clear` | Clears the log. |
