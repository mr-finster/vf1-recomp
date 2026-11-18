VIRTUA FIGHTER RECOMP (preview)
===============================

An unofficial fan project, not made, approved or supported by SEGA. Run it at your own risk.

Virtua Fighter (Sega Model 1, 1993), statically recompiled for the PC: the arcade game's own
code is translated to native code on your machine when it starts, and the rest of the Model 1
board is reimplemented around it. No game files are included: you need your own MAME "vf" set.


WHAT YOU NEED
- Windows 10 or 11, 64-bit.
- Your own copy of the game as MAME's "vf" set (vf.zip). That's all it needs.


FIRST LAUNCH
1. Unzip the VirtuaFighter folder anywhere (not inside Program Files).
2. Run VirtuaFighter.exe. It isn't signed, so Windows SmartScreen may warn the first time:
   click "More info", then "Run anyway".
3. It asks for your vf.zip. Choose it. It's copied into a "roms" folder next to
   VirtuaFighter.exe, so you only do this once.

WHERE YOUR FILES GO (portable by default)
The game keeps everything in its own folder, next to VirtuaFighter.exe: settings, saves,
screenshots, log.txt and your vf.zip. To keep them when you update, unzip the new version over
the old one.
- From an earlier version? The first time, the game copies your settings and saves there from
  %APPDATA%\Virtua Fighter Recomp (which keeps them), and reads your vf.zip from there.
- When it can't use its folder, it uses %APPDATA%\Virtua Fighter Recomp, as before, and says why
  once: the folder can't be written to (Program Files, a read-only drive) or is a system or
  temporary folder (as when it's run from inside the zip without unzipping it).
- A file named userdata.txt next to VirtuaFighter.exe (or in the folder above) keeps everything in
  %APPDATA%\Virtua Fighter Recomp; a portable.txt keeps everything in the game's folder whatever
  happens. An empty one will do: right-click > New > Text Document, and name it userdata or portable.

Keep your ROMs in a folder of your own? Add a line to settings.ini (in the game's data folder,
above):  roms_folder = D:\ROMs\vf
or give it to the program: a shortcut whose Target ends in  --roms "D:\ROMs\vf"  (or set the
environment variable VF_ROMS). The command line wins, then VF_ROMS, then settings.ini. The game looks
there first for vf.zip (and model1io.zip, if you have it) and only reads it; log.txt says which folder it used, or where it
looked when the zip isn't there (it then looks in the usual places, and a zip you then choose is
copied into your ROM folder).


CONTROLS (change them in the menu: Esc, or View/Select on a pad)
Keyboard, player 1:  arrows move   Z guard   X punch   C kick   1 start
Keyboard, player 2:  I J K L move  B guard   N punch   M kick   2 start
Pads (Xbox layout):  d-pad/stick move   X guard   A punch   B kick   Y guard+punch (throw)
                     RB punch+kick   LB guard+kick   RT all three   Start start
Esc menu   P pause   F3 reset   F5 render scale   F6 picture shape   F9 frame timings
F11 fullscreen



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
the game's folder, next to VirtuaFighter.exe (or %APPDATA%\Virtua Fighter Recomp when it can't use that
folder, or with a userdata.txt). Put replacement stage skies in its
"backgrounds" folder (stage_beach_clouds.png and so on) to have them used instead of the originals.


CREDITS
Built on MAME's work on the Model 1 (the V60 CPU, TGP, sound and video), Musashi, ymfm, sljit,
SDL, RmlUi and FreeType: see LICENSES.txt. The recompile was done with Claude Opus 5.5.
