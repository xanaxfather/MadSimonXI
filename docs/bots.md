# Bots

Partners who are played by the computer. Everything is in the menu under **World → Bots and co-op**. **Co-op with Bots** in the main menu, below **Host Server**, and in the pause menu opens the same page. In the main menu one more press of Enter starts a co-op game. `smn_menu_bots 0` takes both entries away.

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

- They revive you and each other, heal themselves, reload, and use their stronger guns in a fight.
- After a level change they are back with the same names and weapons.
- Who falls and gets no help comes back alone after a bit more than a minute, as every player does, and gets new weapons.
- **Add a bot** and **Remove a bot** work at any time, also in the lobby.
- The game has four places, so there are three bots at most. Leave a place free for every friend who wants to join. Only the host needs this tool for the bots.

## Skill and behavior

| Skill | |
|---|---|
| Noob | Reacts late, misses a lot, freezes or runs to you when something comes close, and shoots without looking who is in the way |
| Rookie | Slow and not very exact |
| Regular | An ordinary player |
| Veteran | Fast, aims at heads, reloads in time |
| Aimbot | Sees all around, turns at once and does not miss |
| Mixed | Everybody gets another one |

Left and right on the name of a bot give it a skill of its own.

## What they know about the game

The better their skill, the more of this they do, and the better their timing. Noobs know almost nothing of it.

- **Suiciders** shoot themselves when somebody stands right in front of them. So the bots run up to them, also when they have no bullets left.
- **The saw boss** is hit with melee weapons. They keep away from it, come in while it is after somebody else, and leave again before it strikes. When it is down, all of them go for its back.
- **Saw runners** are never fought. Everybody runs, with you, by sprinting, dodging and jumping. **Saw crazies** are not fought either, but kept away from while the others are dealt with. You can still order an attack.
- **Mace**: they jump right before the charge of the generator.
- **Carcass**: they shoot the heads that come close first, and use their guns, not their fists.
- Weak enemies such as babies and the drowned, and a single slow one, get the nightstick. That saves bullets.
- They dodge the blows of the others, too.
- They run and jump to catch up with you.
- Where it is dark, they switch on a light, but not with a big gun in a fight.
- In the story they take a second pistol when there are many enemies or a strong one. In co-op the game itself doesn't allow two weapons.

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
