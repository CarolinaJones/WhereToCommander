# Where to, Commander?

**A simple launcher replacement for Mass Effect Legendary Edition**

*'Three buttons, one galaxy map, and straight into the game.
Four, if you have ME3Tweaks' Legendary Edition Multiplayer installed.'*

<img width="1920" height="1080" alt="Screenshot_3_multiplayer" src="https://github.com/user-attachments/assets/9b6cc303-a4f5-4b84-bba4-1551b156c8ba" />

**ABOUT**

I adore Mass Effect and have been enjoying modding my game and improving my FemShep for many years!

When Legendary Edition came out, I created a Wineskin (now Sikarugir) custom app with all three Mass Effect Legendary edition apps within, to run on my Mac. I needed a simple launcher, to execute when starting my app and for years I used "Appetizer".
Recently, I decided I wanted my own custom launcher that "feels" like it is part of the original games.

This is a simple exe and ini file, written in C that does not require any external libraries. It works natively in Windows and current versions of Wine.

**INSTALL**
- Put WhereToCommander.exe in your "Mass Effect Legendary Edition" folder and run it.
- It finds the games by itself, whether they are in ME1, ME2 and ME3 or in Game\ME1,Game\ME2 and Game\ME3.
- WhereToCommander.ini is optional; keep it beside the .exe.
-  Legendary Edition Multiplayer (a separate mod by ME3Tweaks, not included) gets its own button if it is installed in its usual place, the LMP folder beside ME1, ME2 and ME3. Without it, nothing changes. To hide the button anyway, set Multiplayer=0 in the .ini.
  
- To uninstall, delete those files. It never changes the game's own files, never
  connects to the internet, and only ever writes to its own .ini (to remember Mute).

**CONTROLS**
| Device | Options |
|:----|:---:|
| Mouse |Click a game|
| Keyboard | 1, 2, 3 (4 for multiplayer), or arrows and Enter. M mutes the ambience. Escape key quits.|
|Controller| D-pad or left stick, then A (Cross on a PlayStation controller)|

The game starts when the launch sound has finished, about five seconds. The launcher stays up until the game is in front, hides while you play, and comes back afterwards.

**LANGUAGE**
  - Click the two letters at the top right (EN to begin with) and choose. It applies to every game that has that language; the panel names any that don't, and they start in English.
  - "English voices" keeps the original voices, with subtitles and menus in your language.
  - Turn subtitles on in the game's own options. The launcher itself is only in English.

**SETTINGS (WhereToCommander.ini)**
-   Window size, volumes, the sound mix, and the switches each game is started with.
-   The ambience and its mix can be changed while it is running: save the file and listen.

**IF SOMETHING ISN'T RIGHT**
| Issue | Try |
|:----|:---:|
| "Not found” | Set Root= in the .ini to the folder that holds ME1, ME2 and ME3. |
| It comes back while the game is loading.| Your copy hands over to a second program as it starts. Set CloseOnLaunch=1. |
| Wrong language |The game is started in English. Change Args= in the .ini.|
| Too small or large| Set Scale= in the .ini (100 is 960 x 540).|
|Slow to start| Effects=0 in the .ini turns off the click and launch sounds, and with them most of the wait.|

**REQUIREMENTS**

 None. This is fully standalone and is a direct replacement for the Mass Effect Legendary Launcher.

**CREDITS**
Concept, direction and sound mix: Carolina Jones
Code and graphics: Claude, by Anthropic.

This is an unofficial fan project. Not made or endorsed by EA or BioWare.
Mass Effect is a trademark of its owner. No game artwork or audio is included.

Thank you to all, in this amazing community of modders! I am not worthy! :-)

Enjoy! x
<img width="1920" height="1080" alt="Screenshot_3_multiplayer" src="https://github.com/user-attachments/assets/865db967-6e20-4ced-a5eb-229b4881f5c0" />
