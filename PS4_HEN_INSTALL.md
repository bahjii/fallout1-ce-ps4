# Fallout 1 CE on PS4 HEN

This community build runs Fallout 1 Community Edition on a PS4 with HEN. The package contains the executable and PS4 support files, including native on-screen text entry for the PS4 controller. It does not contain Fallout game data.

## What you need

- A PS4 running HEN, with an FTP service enabled.
- A legally owned Fallout 1 installation whose files you can access on a PC.
- The PKG in [`release-assets/Fallout1-PS4-HEN-cutscene-fix.pkg`](release-assets/Fallout1-PS4-HEN-cutscene-fix.pkg).

## Install the PKG

1. Copy the PKG to a USB drive formatted as exFAT or FAT32, or transfer it to the PS4 using your usual HEN workflow.
2. On the PS4, open **Settings → Debug Settings → Game → Package Installer** and install the Fallout Community Edition package.
3. Installing the updated PKG replaces the app build. Keep your existing `/data/fallout1/` folder; the PKG does not replace or copy game data.

## Copy your Fallout 1 data

1. Start the FTP service on the PS4 and note the IP address and FTP port shown by your setup.
2. Connect to that address from a computer with an FTP client.
3. Create `/data/fallout1/` on the PS4 if it does not already exist.
4. Copy the contents of your Fallout 1 installation into `/data/fallout1/`. At minimum, the folder needs `master.dat`, `critter.dat`, and the `data/` folder. Keep the original subfolder layout and copy any `sound/` folder too.
5. Confirm the paths look like this (the contents under `data/` are omitted):

   ```text
   /data/fallout1/master.dat
   /data/fallout1/critter.dat
   /data/fallout1/data/...
   /data/fallout1/sound/...   (if present in your installation)
   ```

   Do not put the files inside another nested `Fallout/` directory. For example, `/data/fallout1/Fallout/master.dat` is one folder too deep.

## Launch

1. Launch Fallout Community Edition from the PS4 home screen.
2. If the boot selector appears, choose the Fallout 1 installation and press **Cross (X)**. If it starts automatically, the port found one game-data folder.
3. Continue past the intro and verify that both gameplay and cutscenes display. Saves are written under the selected game-data folder.
4. When a text field opens, such as a save description or the dialogue **Talk** option, use the PS4 on-screen keyboard. The touchpad can navigate and enter text; confirm or cancel from the keyboard panel.

If the port reports that it cannot find `master.dat`, recheck the path and make sure the transfer completed. The PKG and game data are separate: installing the PKG does not copy the data folder.

## What the cutscene fix changes

Fallout's MVE decoder uses tightly packed frame rows and signed motion-compensation offsets. The PS4 build allocates decoder surfaces with the row pitch expected by that code and keeps the complete signed offset when copying blocks. It then scales the indexed movie frame into the software framebuffer using each surface's actual pitch; the PS4 video output applies its movie scaling when presenting the frame. This avoids the truncated row offsets and indexed-surface scaling path that caused corrupted or black video while audio continued.

The game data is copyrighted and is not included in this repository or PKG. Use files from your own installation; do not upload `master.dat`, `critter.dat`, the `data/` folder, or sound assets to GitHub.

## Text-entry keyboard

The PS4 build opens the system on-screen keyboard for save descriptions, dialogue text, file names, and other text prompts. Accepted text is passed through the game's existing input field, so its normal length limits, editing, and confirmation behavior still apply. The gamepad controls are suppressed while the system keyboard is open.

## Build

For a source build, see [`PS4_BUILD.md`](PS4_BUILD.md). The checked-in PKG was built with the OpenOrbis PS4 toolchain and validated with `PkgTool.Core pkg_validate`.
