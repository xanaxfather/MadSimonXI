# Bug fixes

Mad Simon XI fixes bugs of Cry of Fear while it runs. There is nothing to turn on, and no file of the game is changed. The fixes only repair mistakes. They don't change how the game is meant to look or play.

[Start, menus and sound](#start-menus-and-sound) · [Crashes](#crashes-and-getting-stuck) · [Monsters](#monsters) · [Player and story](#player-and-story) · [Co-op](#co-op) · [Picture](#picture) · [Repaired models](#repaired-models-icons-and-sounds) · [Speed and memory](#speed-and-memory) · [Limits of the engine](#limits-of-the-engine) · [Left out](#left-out)

Most of these bugs were found and first fixed by caixax for [ReCoF](https://github.com/caixax/ReCoF), which is built on [DeCoF](https://github.com/caixax/DeCoF), a reconstruction of the game's source. The fixes here are written again for the original game.

The column **Number** has the number of the bug in ReCoF's list. **own** means that it is not from there, but was found while making Mad Simon XI.

## Start, menus and sound

| Fix | Number |
|---|---|
| A % in a hint, a note, a player's name or a translation no longer crashes the game, and neither does a very long text | B590 |
| Things that were removed stay out of the list of what still has to move or think. The game sometimes went on with one that was gone, and crashed, most of all right after a map had loaded | own |
| Loading a map could crash the game now and then: it looked for a picture that Cry of Fear doesn't have | B357 |
| Letters with accents in menus and notes, as in translations, have their right width and no longer can crash the game | B579 |
| Brightness and Gamma in the video options work at once, without restarting the whole game. A new screen size or window mode is used at once as well: the game used to close and start again for it, and could crash. In a game it is saved and loaded as before (`quick`); if Simon is dead or it is a co-op game, only the picture changes. Max Quality keeps the size of the screen | B307, own |
| The video options list every size that the graphics card offers, also 21:9 and 1366x768, and have a **Borderless window**. The game took only 4:3, 5:4, 16:9 and 16:10, and forgot any other size at the next start | B245, B556 |
| Screens wider than 16:9 see more at the sides. The game cut off the top and the bottom instead | B557 |
| Options in the main menu no longer leaves a second main menu behind when it closes | B397 |
| Confirmation dialogs, Options footers and keyboard binding buttons fit their translated labels | own |
| Film grain has the same strength and softness on the whole screen, in the menu too. The game drew it in tiles that were sharp at the edges and blurred in the middle, which showed as patches on dark screens | own |
| Bumpy floors and walls blend softly from near to far. Their textures jumped from one size to the next, which could show as a faint ring that moved along with Simon, most of all at low resolutions | own |
| Water of a lower floor no longer shines through the ground, and sprites no longer through walls. If no sky was in sight, a cloud model still moved everything drawn after it in front of the walls | own |
| Newspapers, magazines and other props are lit where the flashlight hits them. The game only lit their corners, so a sheet stayed dark in the middle of the beam and then lit up at once | own |
| The mouse wheel scrolls the lists of the options by whole rows, also with a wheel that turns finely | own |
| Lists in **Options → Gameplay** show the value that is set. The game took the value for the number of the row, showed the wrong one or none, and saved that with OK | own |
| **Options → Gameplay** saves what you choose, and **Apply** works. The button stayed gray, and lists saved the number of the row or nothing | own |
| Flat walls and ceilings no longer get dark bands and stripes from ambient occlusion. They followed the view, and depended on the resolution | own |
| The camera no longer follows the mouse while another program is in front of the game, and the game no longer pulls the mouse pointer into its window then | own |
| Water, ambient occlusion and depth of field are right while Simon holds something in both hands. The game draws the left hand in a picture of its own without any walls, so water showed through them and everything got blurry | own |
| Letters in menus are no longer cut off ("1.00" looked like "1.CC") | own |
| The counter of syringes and Medkits has even gaps and one center line, with one, two or three digits | own |
| The Pickaxe has its own picture in the inventory, and its description no longer shows a Sledgehammer with the text too high. The Sledgehammer's description is centred like the other weapons'. Needs the [asset files](installation.md) | own |
| Messages about dual wielding name the Pickaxe and the Shovel instead of calling them "Sledgehammer" | own |
| Bunny hop, the infinite health, stamina and ammo, No view punch, Always first deploy, Raw input and the overlays of the menu are kept for the next start like the other options | own |
| The Pickaxe with Simon's arms gets bloody again | own |
| Snow, embers and ash of the World tab and of Chaos mode are big enough to be seen. Before, they were specks that looked like nothing happened | own |
| The Weather Report of Chaos mode stays above the health and stamina bars | own |
| Chaos events work with something in both hands, like a gun and the phone. The flood, Do Not Step on Red, the plants, the fog and many others had no water, tiles or plants at all, and events that move the view, like Quicksand, turned the whole screen black | own |
| The Flood comes along down the stairs and up to another floor, and its water can be seen in the dark. A few steps down were enough to have it above the eyes, where it looked like no water at all until you jumped | own |
| Quicksand can be seen in dark rooms, and the hands with the gun stay in view while Simon sinks or shrinks | own |
| No loose arm floats in the air with two weapons and a camera behind Simon: in Chaos events, the free camera and when you play as a monster | own |
| Walls and floors at the edges are no longer missing with a very wide view: Camera FOV above about 105, and the lenses of Chaos mode | own |
| The picture gets its colors and the music back when the Simon of the book leaves without dying, after Wrong Boss Fight or an undo in the spawn menu. Before, it stayed gray until the next map | own |
| Darkness Follows and Living Shadows are dark, but no longer completely black, and the shadows can be seen crawling | own |
| Hands and phone keep their light during Big Heads, Statues of Metal, Glowing Monsters and X-Ray Vision | own |
| The Black Hole of Chaos mode is a hole. It was only purple light, and it pulled Simon into its middle, where nothing could be seen | own |
| The rounds of a gun in the inventory are right while you hold it together with another weapon, such as a pistol with the knife. Before, the number stayed old until you equipped one of them alone | own |
| The rounds, the marks under syringes and the signs for combining no longer show through the menu of an item (Equip, Combine, Drop). | own |
| The Chaos events about bullets, from Explosive Bullets to Party Gun, work with two weapons and with Infinite ammo. They went by the magazine, so they noticed no shot at all there | own |
| Through Their Eyes looks through a monster that sees Simon, and brings one along where there is none. In many rooms it showed a wall or nothing | own |
| The Pickaxe shows Simon's arms and [outfit](outfits.md) instead of other arms, outside the doctor's maps and Out of It. Needs the [asset files](installation.md) | own |
| The game no longer freezes for about 18 seconds before the main menu | B301 |
| Any key or click skips the whole intro, and the window no longer hangs while it plays. Closing the window during the intro ends the game. See [Quick start](menu.md#speed) | own |
| Crashes that gave no [report](menu.md#when-the-game-crashes) have one now, also those where Windows ends the game at once and those while it is closed | own |
| Closing the window ends the game properly instead of with a crash | B352 |
| Sounds and voices go on where they stopped when you leave the pause menu | B544 |
| The game may use all processor cores, not only the first | B254 |
| The music of the main menu no longer starts twice, the first time too loud for half a second | B496 |
| Keys work at once after a level has loaded. The game ignored them for up to half a second when playing alone | B248 |
| Notes are shown in the language you chose. The path of a translated one was too long and wrote over the next page | B150 |
| After a fade, the sound comes back as fast as the map asked, not as fast as it went | B219 |
| Gun sounds no longer go silent by chance. Every shot, every burst of the MP5 and the TMP, and every song used up a place for sounds for good. After about 760 there was none left | B173 |
| Keypads and computers no longer take what you type into another program while the game is behind it | B068 |
| The page of the unlockables takes clicks at once. It compared them with a time that was never set | B155 |
| The 3D menu stays visible around the unlockables instead of a black screen. `smn_menu_background 0` brings the black back | own |
| **Esc** also leaves the unlockables, their Information page and the book with the unlocked hints | own |
| Sounds of the player in a recording (demo) are played as loud as they were | B230 |
| After one failed start, the game no longer stays without the graphics card for good. The launcher puts this right as well | B279 |

## Crashes and getting stuck

| Fix | Number |
|---|---|
| Crashes in the statue puzzle, the fight on the roof and with companions | B066, B069, B092 |
| A crash between two maps | B573 |
| The game closes at once after Quit. Mad Simon XI crashed on the way out, and Windows could keep it for a minute to report that | own |
| A crash at the next map if the last one was started with capital letters, as in `map C_start` | own |
| A saved game with a TMP, MP5, FAMAS, axe or camera that is not unlocked could crash when it was loaded | own |
| A crash when a weapon was removed while somebody still had it in the hands, as when a bot left with a rifle | own |
| Doors of the last map could be drawn on the next one | B177 |
| You can't get stuck in the wheelchair again after the last fight | B123, B006 |
| Texts that the engine puts together no longer write over each other | B210 |
| The last letter that fits into the chat no longer writes behind its line | B208 |
| A map or campaign from the internet can no longer change your keys, settings files or name, or close the game. Commands that maps need still work | B589, B591 |

## Monsters

| Fix | Number |
|---|---|
| The Sawrunner's chainsaw plays its hit sound on a hit and its miss sound on a miss, not the other way round | B046 |
| A shot at the Faster's head makes sparks and the sound once, not twice | B027 |
| Monsters no longer walk through thin walls, or end up in one after a scene | B118, B119 |
| They turn at the same speed at any frame rate | B117 |
| They see from their eyes, not from a random place | B085 |
| Crawlers notice you and come after you again. Their eyes were put 50 units to one side, often in a wall | B290 |
| Dying with a burning flare in the hand no longer makes the throw pick a weapon for the dead Simon, which could crash | B105 |
| Exploding heads hurt those nearby, not somewhere else | B051 |
| Crawlers make their crawling sounds | B303 |
| The saw hits at its own pace instead of with every frame | B047 |
| Dead babies stay dead | B048 |
| The fourth Twitcher and the Faceless use their own health and damage | B025, B026 |
| Monsters of custom campaigns keep all of their sounds after loading | B050 |
| The scene with the Crazy Bitch checks only the gun that Simon really holds | B052 |
| The body of a dead monster no longer flickers or vanishes when you look at it from certain places. The game treated it as a small point on the ground and hid it when that point was out of sight | own |
| The Camera of Death also sees monsters whose eyes are hidden, such as the spitters outside the train | B570 |

## Player and story

| Fix | Number |
|---|---|
| God mode stays on after climbing a ladder. The ladder turned it off when Simon got off | own |
| The revolver's reload sounds play in full. Each was cut off at once by a sound of the rifle | B137 |
| Simon's sleeve is heard when he draws the shotgun. The game looked for the sound in the wrong folder | own |
| An empty MP5 stays at the eye while aiming. Each click drew it again | B087 |
| The switchblade can hit again as soon as it is back up after a sprint, not twice as late | B020 |
| The last of the 16 documents is no longer written over the fade, the iron sights and Simon's clothes | B142 |
| Room echo that wobbles does so on the right side as well | B233 |
| A name in the intro no longer stays on the screen when the next one comes early | B180 |
| The 16th document no longer overwrites the iron sights, the fade of the screen and Simon's clothes. The list of documents had one place too few | B133 |
| Memory no longer grows by about 3 MB with every level loaded. Menus, the inventory, hints and messages loaded their pictures again each time and never freed the old ones | B191 |
| **Clear inventory** after loading a game also takes the melee weapons and the camera. They lost the name of their item in the saved game | own |
| Chaos effects that turn the view keep its direction within one turn, so long spins don't make the aim jitter | own |
| The nightstick's three attacks work as intended | B022 |
| The doctor's mask stays off after a level change | B289 |
| A morphine trip and the blur of a map no longer end each other | B569 |
| A score of 9 to 12 gets its grade | B080 |
| Hoodies and book pages no longer disappear because of a later one | B567 |
| The right player sets off a trigger with three players | B079 |
| Combining two items no longer affects the next click | B151 |
| Flickering lights come back whole after loading | B227 |
| A tape recorder that refuses to save no longer allows saving from the console | B242 |
| Loading a game that was saved without music stops the music from before, such as the one of the death screen | B104 |
| The music behind a door fades in for as long as the map says, instead of starting at full volume | B063 |
| The third attack of the switchblade has its own animation. The game showed the second one again | B019 |
| The phone moves in Simon's hand during a call. Its animation started again in every frame, so it stood still | B110 |
| The heartbeat near a Stranger no longer sends the same darkness in every frame | B112 |
| Steps on twigs always make a sound. One in nine was silent, and the ninth sound was never used | B126 |
| A click no longer skips the statistics at the end of the game while they are still fading in | B309 |

## Co-op

Most of these work on the computer that hosts the game. They were checked in a hosted game with one player, but not yet with several people.

| Fix | Number |
|---|---|
| Going back through a door right after a level change no longer ends in a black screen where nobody can move. Such doors led to a place that the new map does not have. They are shut now and say so | own |
| Voice chat reaches the other players | B426 |
| You see what you type into the chat | B580 |
| Other players no longer block or pull you back while you move. Whoever ran into you, bots most of all, still stopped you for a moment | B417, B440 |
| The game no longer loses the connection after you were on another server | B330 |
| Votes are counted once and can no longer crash the game | B014, B015, B016, B371 |
| Deaths and damage without a cause no longer crash the game | B432, B443 |
| You keep your own things between maps, not somebody else's | B101, B121 |
| A crash when a new game follows a co-op game | B097 |
| Players who have left are gone for the game as well | B320 |
| After being helped up or coming back, you can move and see normally | B100, B441 |
| You don't wait for a cutscene that doesn't exist | B448 |
| Who joins during a scene sees it properly, and its cameras are removed | B445, B447, B587 |
| Players are visible again after going through a door | B430 |
| Doors for several players open with their key and move monsters out of the way | B062 |
| A ladder, telephone or telescope is for one player at a time | B098, B449, B450, B469 |
| The view on ladders is smooth | B552 |
| On a ladder, the view no longer jumps up by a step and back when the last step comes. At the top it glides to the floor instead of dropping | own |
| The journal keeps the codes for doors. After loading or on the next map, their page was empty. In games saved before this fix the number itself is lost, but the page says where it was from | B103 |
| Everybody has their own second weapon and their own accuracy | B467, B468 |
| Lost weapons don't come back, and you can't change weapons while down | B444, B588 |
| The syringe heals the player you look at | B033 |
| Monsters hit the nearest player, and the Drowned goes for the one it fights | B461, B099 |
| Only one chainsaw sound per chainsaw | B462 |
| The lobby checks all players | B017 |
| A player is no longer lost when the server has more to say at once than fits ("Reliable channel overflowed") | B005, B545 |
| Guests get up to 100 updates a second instead of 30, so ladders, lifts and other players move more smoothly | B244 |
| The announcements in the subway, the texts of the truck ride, "It's unlocked" and the fade to black and white reach everybody, not only the host | B102 |
| What a guest does no longer changes the room echo of the host | B329 |
| The lamps of the players are set up once per picture, not for every model, and don't shine in scenes | B176 |
| Cutscenes in co-op can be skipped: the host presses Enter | own |
| The lobby shows the name of everybody. Its list was only filled when somebody's points changed, so whoever came in later had a "-" instead | own |
| With bots, the lobby shows who is ready, also after a slow start. The game only repeated that for the first player | own |
| What is said in a cutscene stops when you skip it, and so do its subtitles. Before, the sound went on. With `smn_skip_cutscenes` and `smn_skip_scene`, lines that were still to come were played as well | own |
| The host can hold two weapons in co-op, as in the story. The game ignored it, and did not take the pair into the hands. `smn_coop_dual 0` is the original | own |

## Picture

| Fix | Number |
|---|---|
| Blood no longer shows up as white or black boxes, as when a window crawler or a Crazy Bitch was shot. The game drew it with the picture that it had used last | own |
| One map without its sky no longer turns off all later skies | B586 |
| Smoke, sparks and other effects no longer go missing at random | B542 |
| They face the camera in scenes | B543 |
| Walls and floors no longer get wrong textures after many levels. Water and rain used names of pictures that the engine reached later on | B181 |
| A fade from gray back to colors starts with full gray instead of a random one | B172 |
| The names of what was unlocked at the end are on the screen on wide and ultrawide screens too | B154 |
| The number of magazines of the right hand no longer has a random brightness when the left one has none | B175 |
| The light of the night vision is no longer doubled | B198 |
| The night vision no longer flickers. Its green had another strength in every picture, by chance | B188 |
| Walls that share a texture with a piece of sky or water get the light of lamps again. One such piece made the graphics driver leave out the whole group | own |
| Right in front of a wall, on a ladder and behind a low wall, the flashlight lights what Simon looks at. It shone from his hand, so the light was below the edge of the screen or stayed behind the edge | own |
| Next to more than four lamps, things and monsters no longer lose the light of the flashlight. The first lamps of a list won, now it is the flashlight and then the ones that shine the most | own |
| Lamps that are only green light up walls | own |
| Strong bloom no longer turns lit walls and windows plain white | own |
| Lightning no longer shows the edges of the sky as lines, nor dark lines in the rain | own |
| No fine lines in the light of the flashlight on walls right in front of Simon | own |
| Graffiti, posters and blood on walls went in and out while walking, as they lay less in front of their wall than the depth of the picture can tell apart | own |
| Shadows in corners flickered on thin and small things while walking or crouching, as each frame worked them out anew. They now carry over from one frame to the next | own |
| The lake turned brown, with bright lines around everything in front of it, and patches of sky came and went while crouching. It has no ground, so the fog took it for the sky | own |
| The boards of a pier in the rain were one large puddle, and the picture of the railing crept over them while crouching. Wood has no puddles now, and damp ground mirrors only lamps | own |
| Dark patches at the left and right of the lake while crouching or looking down. What nobody has looked at yet takes the colors of the sky at the same height now | own |
| The oars of the boat had a row of dark stripes below them in the water | own |
| The reflected trees on the lake sparkled like static and turned blurry when Simon crouched behind the pier railing. Water now remembers the distant shore in more detail and only traces nearby objects, which also takes less time | own |
| Ripples stretched the last column of the picture into streaks at both sides of the screen. Nearby reflections now fade into the surroundings at the edges | own |
| Steam screenshots came out upside down. The game now sends Steam the finished picture from the top row down, including with supersampling on | own |
| With Better Water off, a white outline followed Simon, the boat and the oars. Fog now stops at the surface drawn by the original water effect | own |
| In the rain, Simon's hood and sleeves shone like a wet floor. Only the ground gets wet now | own |
| Raindrops turned into wide flat wedges when Simon looked up, and right above him there were hardly any | own |
| Slow doors, lifts and trains stood still in one picture and moved twice as far in the next, as their place arrives rounded to an eighth of a unit. They are drawn at the exact place now | own |
| Shadows of lamps in cutscenes faded out and in again after each change of the camera, and in rooms with many lamps the one next to Simon could stay without. Now they are right at once, and twelve lamps have them instead of eight | own |
| A big monster under a lamp, like the one with the chainsaw, lost its shadow as soon as its arms reached above the lamp | own |
| Light dots along the edges of leaves, chairs and lamps in front of dark corners, which glittered while moving | own |

## Repaired models, icons and sounds

These 76 files are from the [Cry of Fear: Unofficial Patch](https://www.moddb.com/mods/cry-of-fear-unofficial-patch) 1.1 by **Kralich**, **Jane Thrace** and **Maximustheone**, who let every project use them. They are in `madsimon/fixed`. The game gets them when it asks for its own, so nothing is replaced, and a file that you have changed yourself stays yours.

- Simon's hands and sleeves with the nightstick, sledgehammer, hunting rifle, G43, MP5, flare and gas mask. The [blood on weapons](weapon-blood.md) fits them.
- The weapons that lie on the ground, and those in the hands of the officers.
- The officers of co-op and of the cutscenes, Book Simon, sick Simon, the doctor, the Faster, the Suicider, and some more.
- The icons of the shotgun and the flare in the inventory, two sounds of the doctor's guns and the shot of the Glock.

Its older Book Simon for the intro is left out. **Repaired models** in the menu, or `smn_fixed_files 0`, brings back the original files from the next start on.

## Speed and memory

**No more short stops**

| Fix | Number |
|---|---|
| A new song is loaded in the background. The game stood still for up to a tenth of a second each time | B364 |
| The loading picture appears at once. The game painted it one pixel at a time, which took over 3 seconds at 2560x1440. See [Quick start](menu.md#speed) | B257 |
| The main menu and maps load faster: textures and the checksums of files are read in a fraction of the time, with the same result | own |
| Picking up an item or reading a hint stutters less: the files of items, hints and weapons are read once in the background when the game starts | B363, B365 |
| The first shot at a wall, the first hit and the first effects of a map no longer stop the picture for a moment: their marks, effects and programs are loaded with the map. The first shot took 18 ms, now 7 | own |
| The first shot with each weapon no longer stops the picture for about 30 ms: the sounds of all weapons are read in the background | own |
| A shot no longer waits for a song that is being loaded | own |
| The first text in a new size stopped the picture for 45 to 70 ms. Its letters are drawn in the background now, and so are the notes of the stutter log | own |
| The first use of the flashlight no longer stops the picture for about 8 ms | own |

**An even frame rate**

| Fix | Number |
|---|---|
| The game no longer stays at 20 frames per second after coming back from another program. That was one cause of it, there may be others | B366 |
| Even frames with vertical sync. A frame limit below the refresh rate, such as 111 on a screen with 144 Hz, showed some pictures twice as long as others: a steady stutter. The screen sets the pace now, see [the frame limit](commands.md#vertical-sync-and-the-frame-limit) | own |
| After one slow place, such as the lake, the frame rate no longer stays at 72 for up to two minutes on a screen with 144 Hz | own |
| After switching to another window and back, the game stuttered for about seven seconds with vertical sync, as it judged the screen by its own slow frames in the background | own |
| Where the graphics card was almost too slow, many pictures stayed for twice as long. One frame is kept in reserve there | own |
| After a slow moment and after changes of the frame limit, even frames are back after one second instead of three to twelve | own |
| **Less input delay** no longer makes a frame late every few seconds where the time is short. It leaves more time now, and stays off for a while where that is not enough | own |

**Less work and memory**

| Fix | Number |
|---|---|
| Sprites, such as smoke, are found at once instead of searching the list of all models in every frame | B253 |
| A picture that is missing is looked for every 5 seconds, not in every frame | B197 |
| The open inventory no longer reads the files of its items again and again | own |
| The water no longer takes new memory with every map, up to about 100 MB | B182, B192, B568 |
| Maps without water no longer pay for its effect | B194 |
| A lamp out of sight no longer makes the game draw most walls twice | B291 |
| Less work for the blur, for effects and for the pictures in the inventory | B196, B334, B342 |
| Walls, fences and leaves are drawn in large groups, not one by one. Their light is made by the graphics card, so lamps, the flashlight and night vision cost much less | B195, B355 |
| The graphics card moves and lights monsters and weapons, not the processor | B287 |
| Smoke, sparks and blood no longer read their file from the disk each time, and no longer lose that memory | B193 |
| Models that stand still in the maps, about four in five of them, no longer think ten times a second for nothing | B108 |
| Scenes seen through a camera no longer search all things of the map in every frame | B111 |
| Night vision costs the graphics card about half of what it did: the game copied the whole screen once more to make it gray, and drew a second view with nothing in it | B199 |
| Looking back down the dock toward the trees made ambient occlusion more expensive. Smoothing the shadows now takes fewer samples and half the texture memory | own |
| Finished effects of shots, blood and smoke were kept until the next map. Long fights made every frame a little slower | B189 |
| Monsters that look around them went through all 4096 places for things, most of them empty. Now only through the ones in use, with the same result | B107 |
| The light on models costs much less. For each model, the game searched all of its options for three names. With hundreds of models in view, that took longer than drawing them: at the lake 2 of 4.5 ms per frame | own |
| Wet ground, wet blood and water share one copy of the screen instead of making one each. Lights far behind the fog are not worked out for trees any more, and lamp shadows with an even result take fewer samples | own |
| Automatic quality saves time on big screens as well. It lowered the resolution, but light shafts and corner shadows were then drawn finer than before. At 80% a frame takes the graphics card 2.8 ms and not 3.7 at 2560x1440 | own |
| Corner shadows, wet ground, fog and wet blood need less of the graphics card on big screens, most of all in fights in the forest. Above 70 frames per second they take turns: each is worked out anew every second to fourth frame. Overlapping blood stains are drawn once and not up to ten times | own |
| The game can use 4 GB of memory instead of 2. Off until you [switch it on](menu.md#speed) | B277 |

### Measurements

How much processor time one frame took for walls and models, measured with `smn_frame_times` on one PC:

| | Before | Now |
|---|---|---|
| Forest, `c_forest2` | 5.3 ms, 12931 draw calls for walls | 0.9 ms, 212 |
| The same with 10 more monsters, models only | 1.5 ms | 0.3 ms |
| Night vision, `c_doc_city` | 5.4 ms, 10930 | 1.1 ms, 532 |
| Subway, `c_buscity` | 1.1 ms, 1408 | 0.5 ms, 263 |

Trees and other props are drawn from the closest to the farthest, and the gaps between their leaves are not lit. With the lantern in `c_forest1` a whole frame takes the graphics card 3.5 ms and not 4.6 at 2560x1440.

How much time of the graphics card (RTX 3050 Laptop) a whole frame took in fights with three bots, measured with `smn_picture_times`:

| | Before | Now |
|---|---|---|
| `c_cof_forestday`, 2560x1440 | 5.1 ms | 4.0 ms |
| The same at 1920x1080 | 4.0 ms | 3.1 ms |
| The same at 1280x720 | 3.0 ms | 2.5 ms |
| `c_buscity` with much blood, 2560x1440 | 4.1 ms | 2.9 ms |

You only see more frames per second where the processor was the limit, and not more than your screen shows with vertical sync.

## Limits of the engine

The engine has room for only so many things at once. Whatever came after that was left out without a word: monsters were not drawn, smoke and blood stayed away, a new sound cut off another one. This happens most in chaos mode.

| | Game | Now |
|---|---|---|
| Things that are drawn at once | 512 | 4096 |
| Smoke, blood, shells and other short effects | 500 | 2048 |
| Beams | 128 | 1024 |
| Beams that belong to entities | 64 | 127 |
| Particles | 2048 | 8192 |
| Sounds that are not part of the map | 8 | 24 |
| Textures of models and sprites. The game keeps those of the whole session, and ended with "Texture Overflow" when they were too many | 4800 | 16384 |
| Splashes of rain. With more, the game wrote hundreds of errors per second into the console | 4000 | 16000 |

Three limits can't be raised, as other parts of the game have exactly that much room: 256 things near the player, 32 lamps, and 768 models and sounds per map.

## Left out

- **Changes to the look or the rules, and new features.** ReCoF has many of them, such as its menus and fonts. They are not bugs. Two of its options are here as well: [Half-Life movement and skipping door fades](movement.md).
- **Co-op bugs of the lobby, of Steam and of dedicated servers**, and everything about playing the story together, which only ReCoF can do.
- **B091**, a text of the server that is cut off, and **B579**, special letters in the chat.
- **Fixes that load files in the background**, and some more of the renderer. They are too big to add to the running game.
- **Fixes for `cof.exe` itself**, except for its memory limit. Mad Simon XI is only loaded later.
- **B086**, which would change the format of saved games.
- **Bugs that can't be seen in this version of the game**, because no map, text or sound that comes with it leads there: B021, B034, B058, B130, B145, B162, B168 to B170, B174, B179, B225, B234, B243. **B159** is right as it is: co-op is ending 7.
- **B028, B038, B039, B049, B167, B171**: small differences in the look, where nobody can say what was meant.
- **B090, B122**, the file with the things of a co-op player. The game never writes it. Quick slots reach the next map in another way.
- **B205, B504**, a crash when the files of the water are missing. Let Steam check the files of the game.
- **B258**, sound that is set up twice at the start, **B241**, an old advertisement system that finds no server, and **B252**, waiting for the next picture. They cost next to nothing, and changing them could break more.
- **B278**, a picture that Windows enlarges on screens with 125% or more. The launcher of Mad Simon XI already prevents it. Without the launcher, use the compatibility options of `cof.exe`.
- **B250**, 128 MB for models and sounds. The game takes this memory before Mad Simon XI is loaded.
- **B139, B157**: the code of the game is right there.
- **B283**, a room in chapter 5 that remembers an earlier try. Nobody has found where, and speedruns use it.
- **B165, B036**, how the view and the light of a flare look. That is how the game has always been.

If a fix doesn't fit your copy of the game, it stays off and its number is shown in the console when the game starts.
