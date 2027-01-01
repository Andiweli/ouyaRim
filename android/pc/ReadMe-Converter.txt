ouyaRim-Converter
=================

Makes the folder "ouyaRim", which the game needs on the USB drive of your OUYA, from your own Skyrim.
There is no game data in this download.

What you need
- Windows 10 or 11 (64-bit)
- The Elder Scrolls V: Skyrim from Steam, up to date: the game of 2011 (with or without its add-ons, or the
  Legendary Edition), the Special Edition or the Anniversary Edition
- about 20 GB of free space on the drive with this folder
- a USB drive with 10 GB of free space, or 7.5 GB without the add-ons
- ffmpeg for music and voices. If it is missing, the converter offers to let Windows install it.

How to use it
1. Unpack the whole ZIP file, best to a short path such as D:\ouyaRim-Converter.
2. Double-click "ouyaRim-Converter.bat".
   If Windows says "Windows protected your PC", choose "More info", then "Run anyway". The programs
   are not signed.
3. Answer the questions: the add-ons Dawnguard, Hearthfire and Dragonborn (2.5 GB) and the voices of all people
   (2.8 GB, 3.4 GB with the add-ons). Skyrim is usually found by itself.
4. Wait, from a few minutes to half an hour. You can close the window, the next start goes on where it stopped.
   The last step, what is in view in the walled cities, needs a graphics card with Vulkan. Without one it
   takes an hour or more. You can close the window then, start again and choose to finish without it.
5. Copy the finished folder "ouyaRim" to the top level of the USB drive, not into another folder.
   Is there one already? Copy into it and keep its folder "saves": your saved games are in there.

About the Special Edition
It gives the same game as the one of 2011: its larger pictures get the size of 2011, and what comes from the
Creation Club is left out. It has the texts of nine languages, but the voices of one or two.

About the add-ons
A saved game made with an add-on needs it from then on. A saved game made without them goes on with them.

A new version of the converter
Unpack the new converter over the old folder and start it once more. Only what has changed is made again.
After that, "ouyaRim-new-only" holds just the files to replace on the USB drive.

If something goes wrong
- "Programs are missing in the folder bin": your virus scanner has removed them. Windows calls such programs
  "Trojan:Win32/Wacatac.H!ml" at times. That is a guess by a computer model, because they are new and not
  signed. Don't take our word for it: check that your download is the one from
  https://github.com/Andiweli/ouyaRim/releases first. If you want to go on, restore the files in
  "Windows Security", "Virus & threat protection", "Protection history". Leave the protection itself on.
- If a step fails, the message names a file in the folder Work\logs. It says what was wrong.
- You can delete the folder "Work" once everything is on the USB drive. The next run then starts from the
  beginning.

The data comes from your Skyrim. It is for you alone, please don't share it.

Based on the converter of OpenSK-Vita (https://github.com/j-w-i/OpenSK-Vita, MIT licence). The licences are
in the folder "licenses".
