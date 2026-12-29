# What is new

Sleep mode comes first, then the fixes of 28 December for the latest tester report, the hotfixes of 26 and 25 December, and everything since 23 December.

## How to update

**From the version of 28 December:** the converted files have not changed.

1. Unpack the new zip. Move the `build` folder of your 28 December release into it.
2. Run `./build.sh "/path/to/your disc.iso"`, as in the [README](https://github.com/bruder-grimm/re4_psp#readme). It converts nothing again.
3. Copy `build/psp/PSP` to the memory stick, over the old one.

**From an older version:**

- **Do not delete the old `PSP/GAME/RE4PSP` folder this time: your save is in it.** Copy the new version over it, start the game and open Load Game once.
  The save then moves to `PSP/SAVEDATA/RE4PSPORT0000`. From then on you can delete and replace the game's folder.
  [More](https://github.com/bruder-grimm/re4_psp#your-saves)
- **Convert your disc again with this zip.** Without it the clothes, hair and leaves below stay as they were. To save time, move the `build`
  folder of your last release into this one first: then only changed files are converted. You can also start without it. Then copy the
  result over the old one on the memory stick. All steps: [README](https://github.com/bruder-grimm/re4_psp#readme).
- **The movies are required now.** Most cutscenes are movies. If one is missing or cut short, the game says which one and stops, instead of
  showing an empty scene.

## New in this version

- **Sleep:** the power switch works while you play, also during movies. The screen goes black at once; the PSP sleeps about 3.5 seconds later,
  after the game has put 8 MB on the memory stick. Without that much free space the game goes on instead.
- **After loading a save** the game says "Load Successful." instead of "Save Successful."
- **A short read error on the memory stick** no longer stops a loading file: the game tries again.

Sleep was tested on a real PSP from its menu, while playing and during a movie.

## New on 28 December

- **The oncoming truck (r30f)** can be stopped: shoot it before it hits you. Four pistol shots are enough, as on the PS2. Before, the port was much less forgiving here.
- **"You are dead" with a black screen:** the Continue menu was there but could not be seen. It shows now, in every room.
- **Story events and enemies** follow the PS2 version in more rooms: reinforcements after the ambush at r11b, enemies on the island (r405, r406), one
  group in the castle (r204), a door (r20d), and lamps you can shoot (r301, r406).
- **Cable car (r10f):** Leon and Ashley stay in the car and get off on solid ground, down and up. Before, they could end up in another part
  of the map or in mid-air.
- **Ashley on the bulldozer (r30f)** no longer jumps around. The cause, wrong numbers for parts of the walls and floors, is fixed in every place that
  had it (r209, r30f, r320 and the rolling boulders).
- **Opened shelves and boxes in the farm (r104)** are shown open when you come back.
- **Button prompts** after a cutscene no longer count down before you can see them, for example the one after the first chapter.
- **Lake monster:** the crosshair for the harpoon always shows.
- **Merchant:** the inside of the jacket and the hood is there. The same goes for all clothes, hair and leaves that are seen from both sides.
- **Lamps** no longer shine through walls. **Storms:** no strange shadows on the ground when lightning strikes.
- **Waterfalls (r10c):** no wrong patch in the water from some angles.
- **Close look at items:** size and position as on the PS2 for 12 more items.
- **Raising a gun, the bow or the knife** blends in over three frames, as in the original, instead of jumping.
- **PSP menu:** the game has an icon and a short video there, made from your own disc.

- **A freeze while a room loads** is fixed. It could happen when a message was still open.
- **Speed:** what is hidden behind walls is no longer drawn, in every room (new files from the conversion). The waterfalls (r10c) run at 30 fps at the fence
  and at 28 behind the water, where it was 25. A little less work per frame in most rooms.

Tested in the PPSSPP emulator and on a real PSP, room by room. Only in the emulator: the farm's shelves, the close look
at items and the reinforcements at r11b. Not played: the castle lever (r204) and r21a on Easy. For the tests of the rides, Leon could not die.

## New on 26 December

- **Bulldozer ride (r30f):** the game no longer freezes at the second truck, when enemies jump off the bulldozer.
- **Body armor:** Leon's armor is solid again. It was see-through and made holes in everything behind it.
- **Saves have their own folder,** `PSP/SAVEDATA/RE4PSPORT0000`, where the PSP keeps saves of all games.

Tested in the PPSSPP emulator and on a real PSP. For the test of the whole ride, Leon could not die.

## New on 25 December

- **GameCube saves:** `port/tools/gcsave.py` converts them for the PSP, and PSP saves back to `.gci` files. How:
  [README](https://github.com/bruder-grimm/re4_psp#use-gamecube-saves).
- **Merchant:** the "Tune up" button is visible again. A blank plate covered it in every save.
- **"Save failed" although the save was there:** the game writes three times per save, and one failed write was enough for the message. It
  now tries again first. Why a write fails is not known yet.
- **Easy, Normal, Professional and the extra modes** can be chosen from the start, without finishing the game.
- **Damage, health, prices, drops and enemies follow the PS2 version** on each difficulty. The port had the values of the harder USA GameCube
  version. Easy has fewer enemies and some shorter ways.
- **Picture:** light shafts no longer vanish while you walk or turn. The close-up of the bottle caps looks as on the PS2.

The hotfix of 25 December was tested in the PPSSPP emulator, not on a PSP. No difficulty was played through. If something is wrong, please
[report it](https://github.com/bruder-grimm/re4_psp#report-a-problem).

# Since 23 December 2026

## Game

- **Cutscenes and prompts:** a missed prompt no longer leaves Leon stuck. The siege with Luis and Ashley's own section no longer stop the
  game. After a cutscene, Leon stands where the PS2 version puts him.
- **Enemies:** Ganados no longer get stuck at windows and fences. Groups and events that only the PS2 version has are in, for example
  the enemies and fish on the way to the fish well.
- **Things to shoot:** one kind of window ignored bullets. It breaks now, so do lanterns and torches, and the church bell can be shot.
- **Weapons:** scopes and stocks work, the infrared scope shows heat, the Matilda fires bursts, and the Chicago Typewriter never needs a
  reload, as on the PS2.
- **Saves:** all 20 slots work; before, the card was full at about 11. A save that fails says so instead of hanging.
- **Controls:** the d-pad works in menus. Short taps on a prompt count.

## Picture

- **The port's own fog is gone.** The view reaches as far as the game's own fog.
- **Leon's hair** no longer vanishes for single frames, and the hole in the back of the head is closed.
- **Leaves, wire and trees:** no white rims, no black trees.
- **Floors, walls and ceilings:** no missing pieces, no shimmering seams, less flicker between layers.
- **Sharper:** room textures have the PS2's size, and menu pictures keep all their colours.
- **New:** shine on jackets and weapons, heat haze, water refraction and ripples, falling leaves outdoors, the glow over the picture, and
  lights that flicker or move now light the rooms.
- **Menus:** chapter ends and The Mercenaries' menus fill the screen. Save messages say PSP and Memory Stick.

## Speed

Measured on a PSP-2000:

- **Waterfalls (r10c):** 30 fps at the fence in front of them, it was 27. Behind the water 28, it was 25.
- **Village walk:** 29.6 fps, with the far view open and all the new effects. The new shine costs about 1.5 ms of it.
- **Castle hall with the water (r208), with enemies:** 29 fps, measured before the shine was added. It was about 20.
- **Tower (r227), with enemies:** 28.5 fps, also before the shine. It was 19 to 25.

## Freezes and sound

- Fixed: freezes while a room loads, at the start of movies, and on leaving the inventory with some weapons.
- Paused sounds go on where they were. The save menu's music ends with the menu. The title's voice is played to its end.
