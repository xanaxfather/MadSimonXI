[← Back to the README](../README.md)

# World and camera

Two tabs of the [menu](menu.md). Everything is off at first, so the game looks and plays as usual. Your choices are remembered, except for the free camera and the photo mode. **Reset all cheats** on the Setup tab switches everything off again.

## World

<img src="images/map-browser.jpg" alt="The map browser with a picture of the selected map" width="700">

| Category | What is in it |
|---|---|
| **Ending selector** | Compare the current story flags with all five routes and apply one or start its map |
| **Placement randomizer** | Shuffle pickups and enemies independently, now or on fresh maps |
| **Chapters** | Starts at any chapter of the story, its endings, the Doctor mode or one of the other campaigns that are installed |
| **Map browser** | Every installed map with a picture. Type to search. A map of your own gets its picture when you play it for the first time |
| **Time and gravity** | Game speed from 10 to 300 percent, gravity from 0 to 300 percent, and **Freeze time**, which stops everything except for you |
| **Light** | **Fullbright** shows every corner of the map |
| **Lights of your own** | Places lamps with the size, brightness, flicker and color you want, or carries one with you. They are gone when you close the game |
| **Fog** | The fog of the map, none, or your own with color, density and distance |
| **Weather** | Rain, snow, blood rain, embers or ash, as strong as you like |
| **Doors and ways** | Opens the door in sight, unlocks all of them, and switches off invisible walls, map transitions and cutscenes |

### Endings and progress

![Comparing ending 2 with the current route](images/ending-selector.png)

Open **World → Ending selector** during Simon's campaign. The panel at the side shows the choices you have made so far. Highlight an ending to see what it needs. A choice that you haven't come to yet counts as **No**, so the ending can still change while you play.

| Ending | Carcass defeated | P345 given to the doctor | Package delivered |
|---|---|---|---|
| 01 | No | No | No |
| 02 | No | Yes | No |
| 03 | Yes | No | No |
| 04 | Yes | Yes | No |
| 05 | Either | Either | Yes |

To get another ending:

1. **Save first.**
2. Open the ending and choose **Apply**. This changes your choices in the current game.
3. Play on. The game looks at your choices at certain points of the story. If you are already past such a point, its scene does not play again.

**Start ending map** leaves your game and loads the map of the ending right away. The selector itself unlocks nothing.

### What you have unlocked

**Main Menu → Unlockables → Information** lists 25 rewards: endings, modes, equipment and outfits. The percentage counts each of them the same. The page only shows them and changes nothing.

![Information inside the original Unlockables screen](images/unlock-progress.png)

Click **Information** beside **Main Menu**. Red rewards are unlocked, grey ones still locked. Point at a name to see what it is. **Back** or **Esc** returns to the grid.

### Placement randomizer

Shuffles the items or the enemies of a map, so that you don't know what comes next. Single player only.

- **For every new map:** turn on one of the two switches before you go there.
- **For this map:** choose **Shuffle items now** or **Shuffle enemies now**. A counter shows how many were moved.

| What | What happens |
|---|---|
| Items | Trade places with other supplies |
| Waiting enemies | Trade places with another enemy of the same size |
| Keys, puzzle items, the P345, bosses, and whatever the story needs | Stay where they are |

- If nothing on a map fits together, nothing moves, and the counter shows zero.
- Enemies that appear later are only shuffled when you do it by hand.
- Loading a saved game does not shuffle again.
- To undo a shuffle, load an earlier save. Turning the switch off only stops the next ones.

### Good to know

- Chapters and maps start as a new game with nothing in the inventory. Save first.
- A saved game keeps doors that you have unlocked, and lets you walk past parts of the story.
- Without map transitions you can't finish a chapter. Without invisible walls you can fall out of the map.
- A few cutscenes of the game can't be skipped. They play on.
- Freeze time, doors, walls and transitions only work in single player.

## Camera

| Category | What is in it |
|---|---|
| **View** | Field of view, third person with distance, side and height, the free camera and the photo mode |
| **Picture** | Hides the HUD, and removes film grain, blur, head bobbing and the red picture when you are hurt |
| **Crosshair** | Dot, cross, T or circle with size, gap, thickness, color, opacity and outline |
| **Highlights** | Outlines for enemies (red), items (blue), and keys, puzzles, notes and doors that need a key (yellow). With names and distances, and through walls if you want |
| **Behind the scenes** | Triggers, hitboxes and entity names |

Hiding and moving the weapon and its own field of view are on the **Weapons** tab under **In the hands**.

### Free camera and photo mode

Simon stands still while you fly around. The photo mode also stops the time and hides all text.

| Key | What it does |
|---|---|
| Your keys for walking, jump and crouch | Fly. Hold sprint to go faster |
| Mouse wheel | Zoom |
| **Q**, **E** | Tilt |
| Fire | Take a photo, in photo mode. It is saved beside `cof.exe` |
| **H** | Hide the help |
| **Backspace** | Back to Simon |

[All commands](commands.md#world-and-camera)

## Picture options

These are in the game's own menu, under **Options → Gameplay**. You can turn off each one. That brings back the original look, and makes the game faster on weak graphics cards.

**Light and shadows**

| Option | What it does |
|---|---|
| **Better lighting** | The flashlight and lamps fade out softly, and weak light comes back from the walls |
| **Better flashlight** | The beam reaches further and has a bright, soft middle instead of a dark spot with hard rings |
| **Flashlight shadows** | Furniture, monsters, doors and walls throw shadows in the flashlight, and the beam ends on things as it does on walls. It shines from the hand instead of from between the eyes. Needs **Better lighting** |
| **Shadows of lamps** | Monsters, furniture and other things throw soft shadows in the light of the lamps around Simon, up to twelve at once. Light that is painted into the map throws none. Off at low and medium quality |
| **Ambient occlusion** | Darkens corners and the ground below things |
| **Light shafts** | The flashlight, street lamps and other lamps of the map shine through dust in the air. A beam ends where something stands in its way, and flickers along with its lamp |
| **Better muzzle flashes and fire** | A shot lights up the room for a moment. Fires in barrels and fireplaces light what is around them, flicker, and burn more smoothly |
| **Bloom** | Lamps and other bright things shine over their borders |
| **Better contrast** | Things stand out from what is around them, and dark places keep their details |
| **Smooth dark gradients** | No more stripes and rings where the dark gets slowly brighter |
| **Shiny materials and wet blood** | Tiles, glass, metal and wood each shine in their own way in the flashlight, and plaster stays dull. Fresh blood is dark and glossy, and dries within about a minute |
| **Eyes in the dark** | The eyes of monsters catch the flashlight before you see the rest of them, also those of the skin packs. In bright light they hardly show |

**Water, weather and air**

| Option | What it does |
|---|---|
| **Better water and reflections** | Small waves, and a mirror of what stands around the water |
| **Wet ground in rain and snow** | Rain makes the ground dark and shiny, but not below a roof. Puddles mirror the lamps and get rings from the drops. In the snow the ground is a little damp |
| **Better rain** | Rain falls in thin lines that keep their direction when Simon looks up, instead of flat wedges, and there is more of it |
| **Rain drops on the screen** | Drops land on the picture while Simon looks up into the rain, pull together, run down and dry |
| **Better fog** | Fog lies thicker near the ground, drifts, and takes on the light of lamps, also with light shafts off. Outside at night there is a thin mist |
| **Soft smoke and fog** | Smoke, steam and fog fade out where they touch a wall or the floor, without a hard line |
| **Smooth sky above** | The clouds go on evenly when Simon looks straight up, instead of meeting in a star of hard wedges |

**Movement and sharpness**

| Option | What it does |
|---|---|
| **Smooth monster animation** | Monsters move evenly, and one animation flows into the next. Hits work as before |
| **Smooth edges (antialiasing)** | No more stairs along edges, with hardly any cost |
| **Motion blur** | The picture smears while the camera moves. The weapon stays sharp. Off at first |
| **Depth of field** | What Simon looks at is sharp. What is far behind it, or right in front of his eyes, gets soft. Off at first |

**How it plays**

| Option | What it does |
|---|---|
| **HUD size** | Larger health, stamina and messages for high resolutions |
| **Hit feedback** | You feel a melee hit: the weapon stops for a moment, the view kicks, enemies jerk back, and blood, sparks, splinters or dust fly off. Damage stays the same |
| **Blood and bullet holes** | Hits leave more blood on walls and on the floor, which runs down, and bullets leave cracks around the hole. "A lot" is for a mess |
| **Keep buttons that were pressed too early** | A reload, a jump, an attack or a dodge that you press a moment too early still happens |
| **Raw mouse input** | The mouse is read directly, without the acceleration of Windows. Off at first |
| **Race against your ghost** | See [Ghost races](new-game-plus.md#ghost-races). Off at first |
| **Controller** and the four below | See [Controller](controller.md) |

### Graphics presets

**Setup → Graphics** sets all picture options at once. Your own strengths of bloom, grain and the like are kept.

| | |
|---|---|
| **Preset** | Low, Medium, High or Ultra. It says Custom when you change one of the options yourself. |
| **Find the best for this PC** | Measures the presets for a few seconds where you stand and keeps the best one that fits the refresh rate or `fps_max`. Do it in a place with a lot to see. |
| **Supersampling**, **Edge samples** | Supersampling draws the picture larger and scales it down. Edge samples smooth only the edges. Both cost a lot, and can be used together. |
| **Sharp floors** | Keeps textures sharp at a flat angle. |
| **Big textures** | Up to 1024 pixels instead of 512, from the next map on. |
| **Automatic quality** | Keeps the game smooth when the graphics card can't keep up. First it draws corner shadows, light shafts and supersampling more coarsely. If that is not enough, it lowers the resolution of the world in small steps, and raises it again when there is time. On by default. |
| **Lowest resolution** | How far Automatic quality may lower the resolution. 75% by default, Off keeps the full one. The HUD, the menu and all texts always stay sharp. |

The graphics card needed this much per frame at 2400x1350 in the subway, on an RTX 3050 Laptop: Low 1.7 ms, Medium 2.3 ms, High 3.8 ms, Ultra 9.9 ms.

### Comparison

The same place without and with each option.

**Better lighting and better flashlight**

<img src="images/better-lighting.jpg" alt="The flashlight on a wall: a dark spot and hard rings without the options, one bright soft beam with them" width="820">

**Better water and reflections**

<img src="images/better-water.jpg" alt="A pond in the park, without and with a mirror of the van, the trees and the lamps" width="820">

**Light shafts and better fog**

<img src="images/light-shafts.jpg" alt="Street lamps in the park and lamps in a subway tunnel, without and with visible light in the air" width="820">

**Wet ground**

<img src="images/wet-ground.jpg" alt="A path in the rain, dry without the option, with puddles that mirror the street lamps with it" width="820">

**Shiny materials and wet blood**

<img src="images/wet-blood.jpg" alt="Blood on a brick wall in the flashlight, dull without and glistening with the option" width="820">

**Better muzzle flashes**

<img src="images/muzzle-flash.jpg" alt="A shot that lights up the wooden wall of a tunnel" width="600">

**Soft smoke and fog**

<img src="images/soft-smoke.jpg" alt="Steam under a lamp: cut off in a hard line at the floor and wall, and fading out softly" width="820">

**Depth of field (Strong)**

<img src="images/depth-of-field.jpg" alt="A Slower in the street, with a sharp and with a soft background" width="820">

**Motion blur (Normal)**

<img src="images/motion-blur.gif" alt="Turning around in the street without and with motion blur" width="820">

**HUD size**

<img src="images/hud-size.gif" alt="Health, stamina and ammunition from 1x to 3x" width="820">

Ambient occlusion, bloom and contrast together are in the picture of [max quality](max-quality.md).
