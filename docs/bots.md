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

Choose a map and press **Start co-op**. The bots join on their own, and in the lobby they say that they are ready. They are real players of the game with real weapons and ammunition:

- They revive you and each other, you first. Where they can't get to you, they suddenly stand beside you, as long as **Catch up** is on.
- If a saw runner or a saw crazy is next to whoever lies there, one of them becomes the bait: it shoots at him, runs, and keeps him busy far away. Another one waits until he is gone and helps. If he comes back too soon, they start over. A bot that is left alone has to do both, and that does not always work.
- They heal themselves. When it is quiet they do it early, and in a fight as soon as nobody is right next to them. They keep moving while they do it, and take the syringes that lie near you when they are hurt.
- They reload, and use their stronger guns in a fight. With enough ammunition they use them for everybody, also for Sewmos in a narrow hallway. When it gets low, they save it and take the nightstick for the weak ones.
- They bring a few supplies of their own, as no map has enough for four: a magazine when they run low, and another syringe 30 seconds after the last one. `smn_bots_supplies 0` stops that, and they only have what they find.
- Good ones shoot a second pistol or another small gun with the other hand. Big guns need both hands. `smn_bots_dual 0` stops that.
- They hand ammunition and weapons to whoever needs them, you or another bot, and keep enough for themselves. `smn_bots_share 0` stops that. In the story you get ammunition for weapons that you own.
- You can hold two weapons yourself, which the game allows only in the story. That is for the one who hosts the game, and `smn_coop_dual 0` stops it. The game has pictures of Simon with two weapons only for its own pairs of small ones.
- **Enter** skips the cutscene that is running, with what is being said, for everybody. Only the host can do it. With `smn_skip_cutscenes 1` all of them are skipped.
- After a level change they are back with the same names and weapons.
- Who falls and gets no help comes back alone after a bit more than a minute, as every player does, and gets new weapons.
- **Add a bot** and **Remove a bot** work at any time, also in the lobby.
- The game has four places, so there are three bots at most. Leave a place free for every friend who wants to join. Only the host needs this tool for the bots.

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

- **Suiciders** shoot themselves when somebody stands right in front of them. So the bots run up to them, also when they have no bullets left.
- **The saw boss** is hit with melee weapons. They keep away from it, come in while it is after somebody else, and leave again before it strikes. When it is down, all of them go for its back.
- **Saw runners** and **saw crazies** are fought if they can win: they add up the bullets and guns of all bots nearby, what their skill makes of them, his health, and how long they can stay away from him. For a saw crazy a few pistols are enough. A saw runner has 2000 health and takes good guns with a lot of ammunition. Otherwise everybody runs from him, with you, and keeps away from the saw crazy. You can still order an attack.
- **Flying ones** lie under a bed of iron that stops bullets. They shoot past it, at the head if they can.
- **Window crawlers** in the train and others who show only a part of themselves are shot at whatever can be seen of them.
- Whoever stands in front ducks when somebody behind them has no free shot, as in the hallways of the train.
- **Mace**: they jump right before the charge of the generator.
- **Carcass**: they shoot the heads that come close first, and use their guns, not their fists.
- Weak enemies such as babies and the drowned, and a single slow one, get the nightstick. That saves bullets.
- They dodge the blows of the others, too.
- **Tallers** are shot from far away. When one comes close, everybody runs, and nobody stands still beside it.
- **Watros** in co-op are shot from where their arms don't reach. Who has no bullets, or has to follow you, runs past them. In Simon's story they can't be killed, so nobody tries.
- They run and jump to catch up with you. Good ones jump again right as they land and turn in the air, which makes them faster, and they never get tired.
- They go down wells and holes where you did, duck through low tunnels, and slow down before the edge instead of leaping over it.
- They shoot in short bursts, and slower at what is far away.
- Where it is dark, they switch on a light, but not with a big gun in a fight. They hold it in the fist beside the shoulder, as officers do.

Enemies go for the bots like for you. **Enemies go for them** can leave out the annoying ones: saw runners, saw crazies, tallers, strangers and the drowned. **Sawrunner goes for them** and **Saw crazy goes for them** are switches for just these two. Who doesn't go for the bots doesn't hurt them either, not even with a blow that was meant for you. In [chaos mode](chaos-mode.md) they are pushed, hurt, healed and confused like you, which **Chaos hits them, too** turns off.

**Behavior** decides how far they go: careful ones stay close to you and keep away from enemies, bold ones look for them. You can also choose how far behind you they stay, their weapons, whether they pick things up, how much they talk, and whether enemies go for them.

## Friendly fire

Two switches, both off at first: **You can hurt them** and **They can hurt you**. Bots never hurt each other. All of them but the noobs step aside when somebody is in their line of fire.

## Orders

**Follow or wait**, **Go there**, **Attack this**, **Bring me that** and **Come here**. Press F2 on one of them to give it a key. With **Hold fire** they only shoot at what you order them to attack.

## Names

Each bot gets a random name from `cryoffear/madsimon/bot_names.txt`, one in each line. Write your own into it. **New names** picks others.

## Credits

The idea comes from the CoF Bots in [CryOfFear-Coop-Mods](https://github.com/gitAngelHub123/CryOfFear-Coop-Mods) by Angel (gitAngelHub123). The code here is new.
