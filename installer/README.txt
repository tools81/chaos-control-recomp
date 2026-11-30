Chaos Control - native Windows version of the Philips CD-i game
================================================================

You need your own disc image of Chaos Control (USA) for the CD-i: a .cue and
.bin pair with raw 2352-byte sectors. It is not included.

Starting
--------
Run chaoscontrol.exe. The first time, it asks for the disc image (unless the
installer already asked). The path is stored in chaoscontrol.ini next to the
program. You can also put the .cue/.bin in a "rom" folder next to it.

Everything the game writes stays in this folder: chaoscontrol.ini, and the
saves folder (high scores, save states, display settings, recomp.log). Copy
the folder anywhere, for example to a USB stick, and it keeps working.

Controls
--------
  Aim                 mouse, arrow keys (Shift: faster), gamepad stick or d-pad
  Fire / select       left mouse button, Z, Space, A; gamepad A
  Button 2            right mouse button, X, Ctrl, S; gamepad B or Y
  Click in the window to confine the hidden mouse cursor to it (Alt+Tab
  releases it).

  F2   save state to the current slot
  F3   next save slot (0-9)
  F4   load state from the current slot
  F5   invincibility on/off (the player only; enemies are unaffected)
  F6   sprite interpolation on/off (smooth 60 fps sprite motion)
  F7   run-ahead 0 / 1 / 2 fields (less input lag; default 1)
  F9   aspect ratio: 4:3 with blurred sides, 4:3, stretch, zoom
  F10  filter: sharp, smooth, CRT, nearest, Cartoon HD, Cartoon HD+
  F11  fullscreen (also Alt+Enter)
  Esc  quit

chaoscontrol.ini options
------------------------
  rom=C:\path\to\Chaos Control (USA).cue
  runahead=1          0, 1 or 2
  interp_sprites=1    0 or 1
  update_check=1      0 turns off the check for a newer version at start-up
  update_token=...    a GitHub token, only needed if the release repository
                      is private (or set CHAOSCONTROL_GH_TOKEN)

Updates
-------
At start-up the game checks the project's GitHub releases. If a newer version
exists it asks whether to install it, downloads it, replaces the program files
(your saves and chaoscontrol.ini are kept) and starts again.

Command line
------------
  chaoscontrol.exe [disc image] [--fullscreen] [--windowed] [--filter N]
                   [--aspect N] [--runahead N] [--no-interp-sprites]
                   [--invincible] [--no-update] [--version]
