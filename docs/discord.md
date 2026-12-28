[← Back to the README](../README.md)

# Discord profile

Friends can see on Discord what you do in Cry of Fear: the map, your health, how long you play and more. It is off until you switch it on, and it only reads the game, so saves and gameplay stay as they are.

<img src="images/discord-glass.png" alt="The page in the Glass style, with the card beside the options" width="620">

1. Open the Discord app on the same computer. The website is not enough.
2. In the menu: **Setup**, **Discord profile**, **Show it on Discord**.
3. Choose a **Layout**, and change what you like. The card beside the menu shows how it looks right now.

If nothing shows up on your profile, look at **Status** below the card. If it says *Connected*, check in Discord under **Settings**, **Activity Privacy** that sharing your activity is allowed.

## Layouts

| Layout | Shows |
|---|---|
| **Explorer** | Map and chapter |
| **Survivor** | Map, health and damage taken |
| **Fighter** | Weapon and map, kills and deaths |
| **Chaos** | Game mode, how many chaos events there were, map and health |
| **Quiet** | Only the game mode |

## Options

- **First line** and **Second line** have two parts each: map, chapter, game mode, health, damage taken, weapon, kills, deaths, distance walked, difficulty, chaos events, which try this part is, the playtime of all sessions or the endings you have seen. The other numbers count from the start of the game. A try ends with a death, and saving or the next map starts with the first one again.
- **Playtime** counts since the start of the game or since the map has begun.
- **Next to your name** is what the list of friends shows.
- **Picture** and **Small picture**: the map or the cover, and in its corner your health or the game mode. **Text on the picture** appears when somebody points at it.
- **Button to the shop** leads to Cry of Fear on Steam. Discord shows buttons to others, not to yourself.
- **Custom campaigns** work by themselves, also ones that you install later. **Map** shows the name of the campaign as in the menu of the game, and **Chapter** the title that its maps show. A map without a campaign shows its own name.
- **Big moments**: a boss fight ("Fighting Carcass, 60% left") or an ending takes the second line for as long as it lasts.
- **Hide places** leaves out names, chapters and pictures of maps, and the names of bosses and endings, for friends who still want to play the game.

The options are the same in both [menu styles](menu.md#style). Only the preview looks different. In Glass the card looks like the one on Discord, with its controller before the time. Its fonts are the closest free ones, in `madsimon/fonts`: Discord draws the real card itself, in its own font.

<img src="images/discord-default.png" alt="The same page in the default style" width="560">

## Pictures of maps

Discord shows only pictures that were uploaded to its application. Until then, everybody sees the cover. This has to be done once by the owner of the application, not by players:

1. `python tools/presence/make_pictures.py <folder>` makes them all: every map, the cover and the small pictures.
2. Open the application in the [Discord developer portal](https://discord.com/developers/applications), then **Rich Presence**, **Art Assets**, and add the files. Their names have to stay, and 300 are allowed.

The mod notices them by itself at the next start of the game.

## Commands

| Command | |
|---|---|
| `smn_presence` | 1 shows the card, 0 (default) takes it away |
| `smn_presence_line1`, `smn_presence_line1_more`, `smn_presence_line2`, `smn_presence_line2_more`, `smn_presence_tip` | 0 nothing, 1 map, 2 chapter, 3 game mode, 4 health, 5 damage taken, 6 weapon, 7 kills, 8 deaths, 9 distance, 10 difficulty, 11 chaos events, 12 try at this part, 13 playtime of all sessions, 14 endings seen |
| `smn_presence_time` | 0 off, 1 this session, 2 this map |
| `smn_presence_picture` | 0 none, 1 map, 2 cover |
| `smn_presence_badge` | 0 none, 1 health, 2 game mode |
| `smn_presence_status` | Next to your name: 0 the game, 1 the first line |
| `smn_presence_button`, `smn_presence_moments`, `smn_presence_no_spoilers` | 1 is on |
| `smn_presence_info` | Shows in the console what is on the card, and what Discord has confirmed |
