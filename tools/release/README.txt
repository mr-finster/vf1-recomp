VIRTUA FIGHTER RECOMP (preview)
===============================

An unofficial fan project, not made, approved or supported by SEGA. Run it at your own risk.

Virtua Fighter (Sega Model 1, 1993), statically recompiled for the PC: the arcade game's own
code is translated to native code on your machine when it starts, and the rest of the Model 1
board is reimplemented around it. No game files are included: you need your own MAME "vf" set.


WHAT YOU NEED
- A Mac with macOS 11 (Big Sur) or later, Apple silicon or Intel.
- Your own copy of the game as MAME's "vf" set (vf.zip). That's all it needs.


FIRST LAUNCH
1. Unzip and move the "Virtua Fighter Recomp" folder to Applications (or anywhere): the whole
   folder, as the game keeps its files in it, beside the app.
2. The app isn't signed, so the first time macOS won't open it. Double-click it once, close the
   message, then go to System Settings > Privacy & Security, scroll down and click Open Anyway.
   (On macOS 14 and earlier you can instead right-click the app, choose Open, then Open again.)
3. It asks for your vf.zip. Choose it. It's copied into a "roms" folder beside the app, so you
   only do this once.

WHERE YOUR FILES GO (portable by default)
The game keeps everything in the folder the app is in: settings, saves, screenshots, log.txt and
your vf.zip. To keep them when you update, put the new app in the same folder.
- From an earlier version? The first time, the game copies your settings and saves there from
  ~/Library/Application Support/Virtua Fighter Recomp (which keeps them), and reads your vf.zip
  from there.
- When it can't use that folder, it uses ~/Library/Application Support/Virtua Fighter Recomp, as
  before, and says why once: the app hasn't been moved since it was downloaded (macOS runs a hidden
  copy of it: move it with the Finder), it's in /Applications on its own (give it a folder of its
  own there), or the folder can't be written to.
- A file named userdata.txt beside the app (or in the folder above) keeps everything in
  ~/Library/Application Support/Virtua Fighter Recomp; a portable.txt keeps everything beside the
  app whatever happens. An empty file will do.

Keep your ROMs in a folder of your own? Add a line to settings.ini (in the game's data folder,
above):  roms_folder = ~/ROMs/vf
or start it from Terminal:  open "Virtua Fighter Recomp.app" --args --roms ~/ROMs/vf
(or set VF_ROMS). The game looks there first for vf.zip (and model1io.zip, if you have it) and only reads it; log.txt says which
folder it used, or where it looked when the zip isn't there (it then looks in the usual place).


CONTROLS (change them in the menu: Esc, or View/Select on a pad)
Keyboard, player 1:  arrows move   Z guard   X punch   C kick   1 start
Keyboard, player 2:  I J K L move  B guard   N punch   M kick   2 start
Pads (Xbox layout):  d-pad/stick move   X guard   A punch   B kick   Y guard+punch (throw)
                     RB punch+kick   LB guard+kick   RT all three   Start start
Esc menu   P pause   F3 reset   F5 render scale   F6 picture shape   F9 frame timings
F11 fullscreen

8BitDo pads on a Mac: use Switch (S) mode.


OPTIONS
Display: render scale (up to 6x), antialiasing, picture shape (fits the window: widescreen and
ultrawide), background filter, fullscreen. Sound: volume, music, effects and voices.
Game: play style (PC: free play, no boot screen / arcade: coins and credits), reset.
Controls: each player's pad, keys and buttons.
Cheats: a secret character in Akira's spot (Siba, Jeff, Takeru, the Koskol brothers or Dural:
cut from the game, unfinished), infinite energy, one-hit KO, no time limit, a tiny or huge ring.
3D renderer: Auto (the default) draws the 3D on the graphics card, the same picture as the CPU,
unless it is clearly slower on your machine; GPU or CPU to choose yourself. If the GPU ever
draws differently or fails, the game uses the CPU for that run (log.txt says so).


YOUR FILES
Settings, saves (rankings, the operator settings) and your ROMs are in
the folder the app is in (or ~/Library/Application Support/Virtua Fighter Recomp when it can't
use that folder, or with a userdata.txt). Put replacement stage skies in its
"backgrounds" folder (stage_beach_clouds.png and so on) to have them used instead of the originals.


CREDITS
Built on MAME's work on the Model 1 (the V60 CPU, TGP, sound and video), Musashi, ymfm, sljit,
SDL, RmlUi and FreeType: see LICENSES.txt. The recompile was done with Claude Opus 5.5.
