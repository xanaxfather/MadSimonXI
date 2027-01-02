[← Back to the README](../README.md)

# Chaos mode

Every now and then something random happens. There are **505 events** with **1210 variations**. When an event ends, everything it changed goes back to how it was. Running events go on after a level door or a save with the time they have left, but nothing of them gets into the saved game.

<img src="images/chaos-mode.jpg" alt="Nine chaos events" width="820">

## Start it

Open the menu, go to **Chaos** and switch it on. It is always off when the game starts.

- **Speed** goes from one event a minute to two a second.
- **Timing and overlap** has every detail.
- Each category has a page of its own. **Enter** switches an event on or off, **Right** tries it at once.

A banner and a sound tell you what has just happened. The sound differs for good, bad and strange events. The list on the right shows what is still going on.

Some events pretend that the game or the PC is broken. They tell their name a little later: after 7 seconds, after 12 if they draw something over the screen, and at the end if they stop everything else. From then on they are in the list as well.

While the inventory, a note or a keypad is open no new event starts, and names wait until it is closed. Nothing starts in cutscenes. Behind a black or frozen fake screen everything else nearly stands still, so nobody can kill Simon there.

## Events

| Category | Events |
|---|---|
| Screen effects | 40 |
| Camera | 30 |
| Lighting | 30 |
| Movement and time | 62 |
| Monsters | 49 |
| Weapons | 36 |
| Health | 25 |
| World | 38 |
| Visitors and things | 39 |
| Scares and tricks | 37 |
| Sounds | 39 |
| Broken game | 61 |
| Chaos itself | 19 |

Events overlap, and 60 pairs have a name of their own.

**[chaos-events.html](chaos-events.html)** describes every event and variation, with search and pictures. GitHub shows only its source, so download it and open it in a browser.

## Commands

| Command | What it does |
|---|---|
| `smn_chaos` | Switches chaos mode on. It is always off when the game starts. |
| `smn_chaos_grace` | Quiet time after chaos mode is switched on and after a map is loaded. `0` turns it off. |
| `smn_chaos_grace_time` | How long that is, in seconds. Default is `20`. |
| `smn_chaos_interval` | Seconds between events, from `0.1`. Default is `25`. |
| `smn_chaos_jitter` | How far that time may be off, in percent. Default is `15`. |
| `smn_chaos_ramp` | `1` makes the timer slowly faster while you play, `2` quickly. |
| `smn_chaos_burst` | How many events start together, up to `5`. |
| `smn_chaos_length` | How long events last. `0.5` is half as long, `2` is twice as long. |
| `smn_chaos_max` | How many events can run at once. Default is `5`, up to `24` are possible. |
| `smn_chaos_mix` | `0` ends an event when another one of the same kind starts, instead of combining them. |
| `smn_chaos_monsters` | How many monsters from events can be there at once. Default is `12`. |
| `smn_chaos_lethal` | `1` lets events kill you. They leave you with a little health otherwise. |
| `smn_chaos_leave` | `1` makes monsters that came with an event leave after a while. |
| `smn_chaos_flashing` | `0` keeps events with flashing lights away. |
| `smn_chaos_sound`, `smn_chaos_banner`, `smn_chaos_list` | The sound, the banner and the list on the right. |
| `smn_chaos_event <id> [variation]` | Starts an event, for example `smn_chaos_event moon 2`. |
| `smn_chaos_events` | Prints all events with their variations. |
| `smn_chaos_random` | Starts a random event. |
| `smn_chaos_stop` | Ends everything that is running. |
| `smn_chaos_state` | Prints what chaos mode does right now, for bug reports. |
