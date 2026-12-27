<Tower> for the Sega Saturn
===========================

(A model for your package's README.txt: put your game's in place of what is between < and >, and take out what isn't
yours. pack_disc_maker.py puts it in the package.)

<What the game is, in two or three lines.> This package has the Saturn game's programs without their data, and the
program that makes your disc of the game on your computer, with your own <ROM>. Nothing of the game comes in this package.

What you need
-------------
- <tower.zip: which set, and which are not it>;
- <200> MB free while the disc is made; the disc takes <86> MB;
- a Sega Saturn with an optical drive emulator, or a CD-R and a console that reads one; or an emulator, with a Saturn's
  BIOS of yours. <No RAM cartridge is needed.>

Making the disc
---------------
1. Unzip the whole package. The program works beside the folder saturn: leave it where it is.
2. Put <tower.zip> beside the program, or drop it on its window.
3. Start the program for your computer:

   Windows   <Tower Saturn>.exe
             If Windows says that it protected your PC: More info, Run anyway.

   macOS     <Tower Saturn> (macOS)
             macOS stops it the first time, for it does not come from the App Store. Then: System Settings, Privacy &
             Security, and Open Anyway at the bottom. If it asks for your Downloads folder, allow it: the disc is made
             there.

   Linux     ./"<Tower Saturn> (Linux)"      (in a terminal)

4. Make the disc. It leaves the folder <Tower>, with <Tower>.cue and <Tower>.iso, beside the program or in the output
   folder you choose. A disc made there before is replaced once the new one is whole.

The disc has the game's data in it: it is yours alone, never share it.

From a command line:

   "<Tower Saturn>" --rom <tower.zip> --out <folder>

If a file is not the one it needs, the program says which one: it is of another version of the game, or it is damaged.

Playing it
----------
- SAROO: copy the folder <Tower> into SAROO\ISO on its SD card, and start it from its menu.
- Another drive emulator: copy the folder as its manual says.
- A CD-R: burn <Tower>.cue, not the .iso as a file.
- On an emulator: open <Tower>.cue.

<Say here what you tried and what you didn't.>

Controls
--------
<Your game's.>

Licences
--------
The folder licences has those of what the package carries:

- Janus.txt (MIT): the program that makes the disc, and the libraries of the Saturn programs;
- SDL3.txt (zlib) and Kenney-Mini.txt (CC0): the program's window and its letters;
- <your game's own, and those of what else it carries>.

<Tower is a trademark of its owner.> Sega Saturn is a trademark of SEGA. This project is not affiliated with or endorsed
by SEGA.
