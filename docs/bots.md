# Bots

Partners who are played by the computer. Everything is in the menu under **World → Bots and co-op**. **Co-op with Bots** in the pause menu opens the same page. `smn_menu_bots 0` takes the entries of both menus away.

## The page in the main menu

**Co-op with Bots** in the main menu, below **Host Server**, opens a page like the others of the game. Click on the arrows, or use the arrow keys, Tab for the next tab, Enter to start and Esc to go back.

- **Play**: Simon's story, a custom campaign, the co-op campaign, Manhunt, the suicide modes, or any other co-op map that is installed. For a story, **Start** goes on to the difficulty, and **Load Game** to your saved games.
- **Map**: also which of the installed custom campaigns. How many bots, their skill, and whether cutscenes are skipped.
- **Bots**, **Fighting** and **Helping** have all their other options.

Simon's story is played by one person, with partners. The game can't run it for several people.

## In the story

Set **Partners in the story** to 1, 2 or 3. They come along in every campaign for one player, also in custom ones:

- They follow you, fight, warn you, and one of them gives you morphine when you are badly hurt.
- They come to you after doors, level changes and cutscenes, when they are stuck, and when they are too far away. During a cutscene in which you can't move they don't shoot.
- When one of them falls, hold the use key beside them for three seconds. After 45 seconds they get up alone.
- They are never in your saved games. Without this tool, or with 0 partners, a saved game is as it always was.
- They bring you what you have left behind: puzzle items, and in the story also ammunition and morphine. **Bring me that** sends one for what you look at. If your pockets are full, it stays at your feet.
- When you dive, they wait on land, and they are with you again when you are back up.
- Doors and switches of the story are still up to you.
- In the endings Simon comes home alone: they are gone as soon as he is there.

## In co-op

Choose a map and press **Start co-op**. The bots join on their own, and in the lobby they say that they are ready. They are real players of the game with real weapons and ammunition.

**When somebody is down**

- The bots revive you first, then each other. If they can't get to you, they suddenly stand beside you, as long as **Catch up** is on.
- A saw runner or a saw crazy next to whoever lies there? One bot becomes the bait: it shoots, runs, and keeps the enemy busy far away, while another one helps. A bot that is alone has to do both, and that does not always work.
- Who gets no help comes back alone after a bit more than a minute, as every player does, and gets new weapons.

**Healing and ammunition**

- They heal themselves: early when it is quiet, and in a fight as soon as nobody is right next to them. They keep moving, and take the syringes that lie near you when they are hurt.
- They use their stronger guns in a fight. When ammunition gets low, they save it and hit weak enemies with the nightstick.
- No map has enough supplies for four, so they bring a few of their own: a magazine when they run low, and another syringe 30 seconds after the last one.
- They hand ammunition and weapons to whoever needs them, you or another bot, and keep enough for themselves. In the story you get ammunition for weapons that you own.

**Two weapons at once**

- Good bots shoot a second pistol or another small gun with the other hand. Big guns need both hands.
- You can hold two weapons as well, if you host the game. The original allows that only in the story. It has pictures of Simon with two weapons only for its own pairs of small ones.

**Good to know**

- The game has four places, so there are three bots at most. Leave a place free for every friend who wants to join.
- **Add a bot** and **Remove a bot** work at any time, also in the lobby.
- After a level change they are back with the same names and weapons.
- **Enter** skips the cutscene that is running, for everybody. Only the host can do it.
- Only the host needs this tool for the bots.

| Command | What it does |
|---|---|
| `smn_bots_supplies 0` | Bots bring no supplies and only have what they find |
| `smn_bots_share 0` | Bots don't hand out ammunition and weapons |
| `smn_bots_dual 0` | Bots hold only one weapon |
| `smn_coop_dual 0` | You hold only one weapon in co-op |
| `smn_skip_cutscenes 1` | All cutscenes are skipped |

## Skill and behavior

| Skill | |
|---|---|
| Noob | Reacts late, misses a lot, freezes or runs to you when something comes close, and shoots without looking who is in the way |
| Rookie | Slow, aims at the body, and fights with the kick of the gun |
| Regular | An ordinary player, who aims at heads |
| Veteran | Fast, exact, and waits a moment longer for the head |
| Aimbot | Sees all around, turns at once and does not miss |
| Mixed | Everybody gets another one |

From Rookie up they only shoot when the bullet would hit an enemy. They aim at the head as long as it can be hit, and else at the largest part of the body that can. The better they are, the less their guns spread and kick.

Left and right on the name of a bot give it a skill of its own, in the menu while you play. A new skill for all takes that away again.

## What they know about the game

The better their skill, the more of this they do, and the better their timing. Noobs know almost nothing of it.

| Enemy | What the bots do |
|---|---|
| **Suiciders** | Run up to them, also without bullets. A Suicider shoots himself when somebody stands right in front of him |
| **Saw boss** | Use melee weapons. They come in while it is after somebody else, and leave before it strikes. When it is down, all of them go for its back |
| **Saw crazies** | Fight if they can win. A few pistols are enough |
| **Saw runners** | Fight if they can win. That takes good guns with a lot of ammunition, as a saw runner has 2000 health |
| **Flying ones** | Shoot past the iron bed above them, which stops bullets, and at the head if they can |
| **Window crawlers** and others who hide | Shoot at whatever can be seen of them |
| **Mace** | Jump right before the charge of the generator |
| **Carcass** | Shoot the heads that come close first. They use their guns, not their fists |
| **Tallers** | Shoot from far away. When one comes close, everybody runs |
| **Watros** in co-op | Shoot from where the arms don't reach. Who has no bullets, or has to follow you, runs past. In Simon's story they can't be killed, so nobody tries |
| Babies, the drowned, a single slow one | Use the nightstick, to save bullets |

**Can they win against a saw?** They add up the bullets, guns and skill of all bots nearby, the health of the enemy, and how long they can stay away from it. If it is not enough, everybody runs, with you. You can still order an attack.

**In a fight**

- They dodge blows, and shoot in short bursts, slower at what is far away.
- Whoever stands in front ducks when somebody behind them has no free shot, as in the hallways of the train.

**On the way**

- They run and jump to catch up with you, and never get tired. Good ones jump again right as they land and turn in the air, which makes them faster.
- They go down wells and holes where you did, duck through low tunnels, and slow down before an edge.
- Where it is dark, they switch on a light, but not with a big gun in a fight. They hold it in the fist beside the shoulder, as police officers do.

### Who goes for the bots

Enemies attack the bots like you. Who doesn't go for them doesn't hurt them either, not even with a blow that was meant for you.

| Option | What it does |
|---|---|
| **Enemies go for them** | Can leave out the annoying ones: saw runners, saw crazies, tallers, strangers and the drowned |
| **Sawrunner goes for them**, **Saw crazy goes for them** | The same for just one of them |
| **Chaos hits them, too** | In [chaos mode](chaos-mode.md), bots are pushed, hurt, healed and confused like you. Turn it off to leave them out |

### More options

**Behavior** decides how far they go: careful ones stay close to you and keep away from enemies, bold ones look for them. You can also choose how far behind you they stay, their weapons, whether they pick things up, how much they talk, and whether enemies go for them.

## Friendly fire

Two switches, both off at first: **You can hurt them** and **They can hurt you**. Bots never hurt each other. All of them but the noobs step aside when somebody is in their line of fire.

## Orders

**Follow or wait**, **Go there**, **Attack this**, **Bring me that** and **Come here**. Press F2 on one of them to give it a key. With **Hold fire** they only shoot at what you order them to attack.

## Names

Each bot gets a random name from `cryoffear/madsimon/bot_names.txt`, one in each line. Write your own into it. **New names** picks others.

## Credits

The idea comes from the CoF Bots in [CryOfFear-Coop-Mods](https://github.com/gitAngelHub123/CryOfFear-Coop-Mods) by Angel (gitAngelHub123). The code here is new.
