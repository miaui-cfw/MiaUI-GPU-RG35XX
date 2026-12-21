# 🐱 MiaUI - MinUI + Koriki Hybrid for RG35XX (Old Model / OG)

MiaUI is the culmination of over 2 years of (interrupted) passionate development.

This custom firmware was born from a simple goal: to bring the absolute best of [MinUI](https://github.com/shauninman/MinUI-Legacy-RG35XX) (its elegant, distraction-free interface) and [Koriki / Batocera](https://github.com/rg35xx-cfw/Koriki) (its raw hardware power) into a single distribution for the RG35XX legacy models.

<img width="147" alt="imagen" src="https://github.com/user-attachments/assets/4e3dba13-6a21-4555-8245-cd3739115e5b" /> <img width="320" alt="Support N64" src="https://github.com/user-attachments/assets/67651d41-926a-4601-a65b-350120395f29" /> <img width="320" alt="Emulation" src="https://github.com/user-attachments/assets/328ee5d0-57a5-46dc-b175-cddf92d70374" />

This is a heavily optimized, highly opinionated OS designed to maximize performance and unlock new emulators with an uncompromising approach to SD card preservation.

* If you are a developer, [follow our port guide](./DEVELOPER.md).

## 📋 Table of Contents
- [🛡️ SD Card Preservation](#️-sd-card-preservation)
- [🚀 Unleash the RG35XX Power!](#-unleash-the-rg35xx-power)
- [🏆 RetroAchievements (Offline Mode!)](#-retroachievements-offline-mode)
- [🐱 Meet NekoBit](#-meet-nekobit)
- [📺 GPU Display, Scaling & Overlays](#-gpu-display-scaling--overlays)
- [⌨️ Universal Keyboard Mapping & UI](#️-universal-keyboard-mapping--ui)
- [🎨 UI, UX & Navigation Features](#-ui-ux--navigation-features)
- [📂 Organizing Your Library](#-organizing-your-library)
- [🌐 USB Networking & WEB Manager](#-usb-networking--web-manager)
- [🧠 Smart Memory Management (On-Demand SWAP)](#-smart-memory-management-on-demand-swap)
- [🧰 Built-in Helper Apps](#-built-in-helper-apps)
- [💾 After Flashing the SD Card](#-after-flashing-the-sd-card)
- [🩺 When a Something Fails](#-when-a-something-fails)
- [🤝 Contributing & Feedback](#contributing--feedback)
- [❓ Frequently Asked Questions](#-frequently-asked-questions-faq)
 

## 🛡️ SD Card Preservation
The most common point of failure in retro handhelds is SD card corruption. This OS is engineered from the ground up to reduce disk writes to absolute zero wherever possible.

* **Read-Only System Architecture**: The entire MinUI system and core binaries have been moved to /opt. The goal is to keep the OS partition strictly Read-Only, leaving the ROMs partition exclusively for your games, saves and user profile.
* **Aggressive /tmp Utilization**: Features that require constant background writing (like the "Recent Games" list) have been rerouted to volatile RAM (/tmp). This means your "Recents" will reset on reboot, but your SD card's lifespan is extended. (Tip: Use "Collections" for persistent favorites!)
* **Game saves survive a crash**: the in-game save (battery save) is written when you quit, and only if it changed. If the emulator crashes or is killed while you play, it is still written on the way down, and the previous one is kept next to it as `.sav.bak`. Nothing is written periodically. A sudden power loss can't be covered.
* **EXT4 Exclusive:** There is no FAT32 support for the ROMs partition. FAT32 is prone to corruption and slows down boot times. We use ext4 strictly for maximum speed and reliability. **For Windows users, our #1 recommendation is to transfer games using the built-in WEB Manager via USB** ([more info](#-usb-networking--web-manager)). Based on our experience, it is the most reliable, problem-free method. But you *can* use third-party tools to [read](https://www.diskinternals.com/linux-reader/) or [write](https://www.diskinternals.com/linux-writer/) the ext4 SD card directly.

## 🚀 Unleash the RG35XX power!

Most RG35XX distributions have the internal GPU disabled. Not MiaUI 🐱!!! We have unlocked massive performance gains by utilizing the PowerVR SGX544MP GPU.
* **GPU (GL) Rendering in Minarch**: The emulator frontend now runs 3D cores natively on the GPU. Play Dreamcast (Flycast), PSP (PPSSPP), and Nintendo 64 (parallel-n64).
* **Nintendo DS at Full Frame Rate**: DraStic now runs as a minarch core, with the same menu, save states and fast-forward as every other system, and games like Super Mario 64 DS hold a full 60 fps.
* **GameMaker Games Built In**: The system ships [Butterscotch](https://github.com/miaui-cfw/Butterscotch-RG35XX/tree/rg35xx), a GameMaker runner drawn by the GPU, as `/usr/bin/butterscotch`.
* **"Free" Hardware Scaling**: Scaling calculations have been offloaded from the CPU to the GPU. This results in significantly lower battery consumption and frees up enough processing power to make heavy cores and ports run at full speed.
* **A Faster UI, Drawn Entirely by the GPU**: Everything on the screen (main menu, in-game menus, system tools) is GPU-rendered. And now when you are navigating on the menus the usage dropped to about 5% and Big game folders now open almost instantly!
* **Lightning Fast Boot**: The original Koriki boot sequence was completely rewritten from scratch. From powering on to picking a game, the system now boots in just 3 to 6 seconds (depending on your SD card speed).

<img width="320" alt="n64" src="https://github.com/user-attachments/assets/08d79041-ef70-4def-8c2f-412d99b930f5" /> <img width="320" src="https://github.com/user-attachments/assets/a5a8c74f-135d-4335-9839-a1f108043c48" />

## 🏆 RetroAchievements (Offline Mode!)
Earn achievements directly on your console with no internet connection required. Inspired by the amazing work from [NextUI](https://github.com/LoveRetro/NextUI/tree/main/workspace/all/minarch).

<img width="320" alt="captura-ra2" src="https://github.com/user-attachments/assets/b8f44da3-7856-4542-a1cc-b82e76580620" /> <img width="320" alt="captura-ra3" src="https://github.com/user-attachments/assets/08ac2c66-f215-4c53-8aa4-a6c7d1737771" /> <img height="240" alt="ra-gui-dw" src="https://github.com/user-attachments/assets/291aa32c-8f95-49cf-9e74-3ae5a167b40a" />

- **Download Once, Play Anywhere:** Download achievement sets right on the console using the **RetroAchievements.pak** (via USB network) or use our new [Desktop Companion App (`ra_fetch_gui`)](https://github.com/miaui-cfw/rs_fetch_gui/releases) for Windows/macOS/Linux. It uses your PC's internet to safely inject achievements straight to your console!
- **Rich Notifications:** Unlock pop-ups feature a trophy icon, points earned, and a short chime. Pop-ups queue up and slide in smoothly.
- **In-Game Tracking:** Check your achievement list, progress, and points directly from the in-game menu.
- **Nintendo DS too:** achievements work with the DraStic core, including the games' main RAM and data TCM.
- **Hardcore Mode:** When achievements are on, save states are disabled (battery saves still work). You can toggle this off per-game to bring save states back.

## 🐱 Meet NekoBit

A virtual companion living in your main menu, inspired by [PakUI BitPal](https://github.com/tenlevels/PakUI/tree/main) but deeply integrated, zero-cost C port running purely on the GPU (GLES). It uses only 4.8% idle CPU, leaving emulation totally untouched. 

<img width="320" alt="captura-ra0" src="https://github.com/user-attachments/assets/bf3850b3-0fd0-41b3-b5fc-74ea60bf9272" /> <img width="320" alt="captura-ra1" src="https://github.com/user-attachments/assets/c7b3f4e7-15c8-4329-8763-263940752bb0" />

- **Interactive Pet:** Press **SELECT** on the main menu to wake NekoBit up. 
- **Missions & Progression:** Accept missions to play specific systems or unlock achievements. Earn XP, level up, and change moods based on your gameplay. (Mastery rewards included!)
- **XP Curve:** _NekoBit_ is designed to be a **long-term** companion. To ensure it stays fun for years, I carefully crafted an XP curve that scales dynamically as you reach higher levels.
- **Zero SD Wear:** This system lives entirely in volatile RAM (`tmpfs`) while you navigate or play. Your pet's progress is only written to the SD card safely during the system power-off sequence!

### Got a high-level NekoBit? Prove it! 🏆
 👉 Drop a screenshot of your pet's level and mood on your favorite social network using `#MiaUI` and `#NekoBit`. We can't wait to see how far you and your digital companion have come.
 
## 📺 GPU Display, Scaling & Overlays
Scaling has been completely rewritten to leverage the GPU, giving you pixel-perfect control with zero CPU cost. Every scaling and sharpness setting works in GL mode too!
* **4 Hardware Scaling Modes:** Aspect, Fullscreen, Native (perfect integer scaling), and Cropped.
* **32-Bit Color & Overlays:** Added support for image overlays, [perfect](https://github.com/ourigen/perfect_overlays/) for handheld consoles like Game Boy. In-game overlays are now 32-bit, so gradients show no banding.
 * Easy! Just rename (or remove) the overlay.png in their /Emus/GBx.pak folder :) 
* **Overlay On/Off:** turn a system's or a game's overlay off from the in-game menu (**Options > Frontend > Overlay**), or all of them at once from the Quick Menu (**MinArch > Overlays**). A switched-off overlay isn't even loaded, so it uses no memory.
* **Screen Position:** when the picture doesn't fill the screen's height, put it **Centered** (default), at the **Top** or at the **Bottom** (**Options > Frontend > Screen Position**), per system or per game. Handy when an overlay's logo would cover the game, like the Game Boy Advance one. It costs nothing per frame (tested on GB, GBA and MD).

<img alt="Scaling modes" src="https://github.com/user-attachments/assets/07251234-21f7-4806-9f2d-175f013ada6a" />

👉 Do you prefer other overlays, or want to change/remove them? Just rename, add, or remove the `overlay.png` in the respective /Emus/xxx.pak folder :)


## ⌨️ Universal Keyboard Mapping & UI
Map any physical gamepad button to a keyboard key directly from the frontend menu. Added new `bind_key` tag to CFG for games and Core files.

<img height="240" alt="Keyboard Map Menu" src="https://github.com/user-attachments/assets/faa699bf-709f-4b1f-93ff-235f30c3ade6" /> <img height="240" alt="Bind Key" src="https://github.com/user-attachments/assets/445d57c6-2cba-4987-9610-d6a453cd7360" /> <img height="240" alt="Bind Key" src="https://github.com/user-attachments/assets/5cea1661-928f-4816-a952-77a552cb64f1" />

## 🎨 UI, UX & Navigation Features

- **New Quick Menu:** Press **MENU** on the main screen for Settings (sleep and power-off timers, Kids Mode, clock), MinArch (overlays and achievements), Network modes, Tools, Collections and About.
- **MAME Name Translation:** Arcade games display their proper, readable titles instead of cryptic zip names.
- **Threaded Boxart & Backgrounds:** Scroll through lists blazing fast! Images load on a separate background thread to prevent stuttering. 

<img width="320" alt="imagen" src="https://github.com/user-attachments/assets/acf58e29-8b0c-49bb-976c-0475675f36c7" /> <img width="320" alt="Boxart in MinUI!" src="https://github.com/user-attachments/assets/8cd9d17f-3ba3-4c44-8db8-3e74e1106cae" /> 

👉 Sorting, hiding, tags, box art, collections and multi-disc games: see [📂 Organizing Your Library](#-organizing-your-library).

### 🐱 The Battery Charge Cat
<img width="320" src="https://github.com/user-attachments/assets/4cbedc1c-4c02-4a26-8313-8cf70890cafd" /> <img width="320" src="https://github.com/user-attachments/assets/0c9d1438-4df5-437a-96f7-99b27dd9cac1" />

Because every great OS needs one. TOP FEATURE!

## 📂 Organizing Your Library

Everything here works by **renaming files and folders** on the SD card: no settings and nothing to install. It works in `Roms`, `Ports`, `Tools` and in any subfolder.

### System folders and tags
Each system is a folder in `Roms/` named `Display Name (TAG)`. The **TAG** in parentheses picks the emulator (`Emus/TAG.pak`); the part before it is just the name you see, so you can rename it freely:
```
Roms/Nintendo SNES (SFC)/     → shows as "Nintendo SNES", runs with SFC.pak
Roms/Super Famicom (SFC)/     → same emulator, your own name
```
A system shows up in the main menu only when its folder has at least one game and its emulator pak exists.

**Two folders, one entry:** folders with the same name before the tag are merged into a single entry, and each game still runs with its own folder's emulator. MiaUI uses this itself:
```
Roms/Pico-8 (PICO8)/          ┐
Roms/Pico-8 (PICO4)/          ┘→ one "Pico-8" entry with the games of both folders
```

### Custom order: the `1)` prefix
Lists are sorted alphabetically. To choose your own order, start a name with a number and a closing parenthesis: the number sets the order and **is hidden on screen**.
```
Roms/
├── 01) Nintendo SNES (SFC)/       → "Nintendo SNES"     (1st)
├── 02) Sega Megadrive (MD)/       → "Sega Megadrive"    (2nd)
├── 03) Sony PlayStation (PS)/     → "Sony PlayStation"  (3rd)
└── Atari 2600 (STELLA)/           → "Atari 2600"        (after the numbered ones)
```
- It works for games too, for example a saga in release order:
  ```
  Roms/Sega Megadrive (MD)/Sonic/
  ├── 1) Sonic the Hedgehog (USA).md      → "Sonic the Hedgehog"
  ├── 2) Sonic the Hedgehog 2 (USA).md    → "Sonic the Hedgehog 2"
  └── 3) Sonic & Knuckles (USA).md        → "Sonic & Knuckles"
  ```
- Numbered entries come first; the rest follow in alphabetical order.
- **Use leading zeros** if you have more than nine (`01)` … `12)`): the order compares text, so `10)` would come before `2)`.

### Clean names on screen
MiaUI shows a tidy name and never changes your files:
| File on the SD card | Shown as |
|---|---|
| `Super Mario World (USA) [!].sfc` | Super Mario World |
| `05. Streets of Rage 2.md` | Streets of Rage 2 |
| `sf2.zip` (arcade) | Street Fighter II: The World Warrior |

- The extension and any `(...)` or `[...]` tags at the end are hidden.
- A number followed by a dot (`05. `) is hidden too, but unlike `1)` **it doesn't change the order**: the list is sorted by the clean name.
- Arcade zips show the full game title instead of the short set name.
- When two games end up with the same name, for example `Tetris (USA).gb` and `Tetris (Japan).gb`, the full file name is shown with them so you can tell them apart.

### Hiding files and folders
- Names starting with a dot are hidden: `.media`, `.Old games/`
- Names ending in `.disabled` are hidden: `Nintendo 64 (N64).disabled/`, `Bad dump.sfc.disabled`. Remove the ending to show them again.
- `neogeo.zip` (the Neo Geo BIOS) is always hidden from game lists.

### Visual tags: `[DRK]` and `[SWAP]`
Add a tag anywhere in the name; like any bracket tag, it is hidden on screen.
* **`[DRK]`** (also `(DRK)`, `[DARK]`, `(DARK)`): draws the row darker. Use it to split long lists into groups or to tone down folders you rarely open. MiaUI's own Tools use it: `Tools/1) System [DRK]/`.
* **`[SWAP]`** (also `[SWP]`, `(SWP)`, `(SWAP)`): shows a small memory card icon and turns on the SWAP memory for that game or port only. See [Smart Memory Management](#-smart-memory-management-on-demand-swap).

```
Roms/MSDos (DOSBOX)/
├── 1) Favourites/                      → "Favourites"
├── 2) Finished [DRK]/                  → "Finished", darker
└── Heavy Game [SWAP].zip               → "Heavy Game", with the SWAP icon
```

<img width="320" alt="DRK" src="https://github.com/user-attachments/assets/14322c8f-415d-4740-8a46-ad5db6ec0427" /> <img width="320" alt="SWAP" src="https://github.com/user-attachments/assets/9cae5065-7a47-4812-b4c9-6bd22450ed10" />

### Box art and backgrounds
Images go in a hidden `.media` folder next to the games, named like the game without its extension:
```
Roms/Sega Megadrive (MD)/
├── Streets of Rage 2 (USA).md
└── .media/
    ├── Streets of Rage 2 (USA).png     → box art for that game
    └── Sonic.png                       → box art for the "Sonic" subfolder
```
- **Folder background:** `.media/bg.png` **inside** a folder is shown while that folder is selected in the list above it (`Roms/Sega Megadrive (MD)/.media/bg.png` for the Mega Drive entry on the main menu).
- **System art on the main menu:** `Roms/.media/Sega Megadrive (MD).png`.
- **Collection backgrounds:** a list's image in `Collections/.media/`, named like the list, is shown as a full-screen background while that list is selected:
  ```
  Collections/
  ├── Mario.txt
  └── .media/
      ├── bg.png          → background of the "Collections" entry on the main menu
      └── Mario.png       → background of the "Mario" list
  ```
- The [Mini Scrapper](#-built-in-helper-apps) fills `.media` for you.

### Games in their own folder
A folder that holds a `.cue` with **the same name as the folder** opens as a game, straight away:
```
Roms/Sony PlayStation (PS)/
└── Vagrant Story (USA)/
    ├── Vagrant Story (USA).cue      ← same name as the folder
    └── Vagrant Story (USA).bin
```

### Multi-disc games (PS1, floppies, tapes)
MiaUI changes discs with an `.m3u` playlist; you don't need RetroArch.

1. Make a folder named after the game, and put the discs inside it, plus an `.m3u` file with **exactly the same name as the folder**:
   ```
   Roms/Sony PlayStation (PS)/
   └── Final Fantasy VII (USA)/
       ├── Final Fantasy VII (USA).m3u
       ├── Final Fantasy VII (USA) (Disc 1).chd
       ├── Final Fantasy VII (USA) (Disc 2).chd
       └── Final Fantasy VII (USA) (Disc 3).chd
   ```
2. The `.m3u` is a plain text file with the disc files, one per line, in order:
   ```
   Final Fantasy VII (USA) (Disc 1).chd
   Final Fantasy VII (USA) (Disc 2).chd
   Final Fantasy VII (USA) (Disc 3).chd
   ```
   Both `.chd` and `.cue` work. With `.cue`, list the `.cue` files, not the `.bin` files.
3. **Playing:** the folder shows up as one game. Opening it starts the first disc, or the last one you played. When the game asks for another disc, press **MENU**: the first row (Continue) shows **Disc 1**. Change the disc with **Left/Right**, then press **A** to keep playing. Save states remember which disc was in use.

Floppy-disk and tape computers like the Amstrad CPC or the ZX Spectrum work the same way: put the `.dsk`/`.tap` files in the game's folder and list them in the `.m3u` (for example side A and side B).
```
Roms/Amstrad CPC (CPC)/
└── Game Name/
    ├── Game Name.m3u
    ├── Game Name (Side A).dsk
    └── Game Name (Side B).dsk
```
> **Note:** naming files "(Disc 1)", "(Disc 2)"… is not enough on its own: the `.m3u` inside the folder is what makes it work. If its name doesn't match the folder name exactly, the discs show up as separate games.

**Famicom Disk System (`.fds`):** no folder or `.m3u` needed. All the sides are already inside the one `.fds` file. When the game asks for another side ("SIDE B", "ERR.07"…), press **MENU**: the Continue row shows **Disc 1A**. Pick the side with **Left/Right** (1A, 1B, 2A…) and press **A**. The drive stays empty for a second and then takes the new side, as if you swapped the disk by hand. FDS games need the BIOS `disksys.rom` in `Bios/FC`.

### Collections
Your own lists ("Mario Games", "RPGs"…) without copying any ROM. They appear as **Collections** on the main menu.
- **On the console:** in a game list, hold **SELECT** and press **Y** to tick the collections that game belongs to. Quick Menu > **Collections** creates and deletes lists and adds games to them (deleting a list never deletes its games).
- **By hand:** a plain `.txt` file in the `Collections` folder, with one game path per line, starting at the SD card root:
  ```
  Collections/Zelda.txt:
  /Roms/Nintendo SNES (SFC)/Legend of Zelda, The - A Link to the Past (USA).sfc
  /Roms/Nintendo Game Boy Color (GBC)/Legend of Zelda, The - Link's Awakening DX (USA).gbc
  ```
  The `1)` prefix also sorts your lists: `Collections/1) Favourites.txt`.

### Moving around long lists
- **Left/Right** jump a page; **L1/R1** jump to the previous/next letter.
- Hold **SELECT + START** and press **X** to delete the selected game (not in Kids Mode).

## 🌐 USB Networking & WEB Manager

<img width="320" alt="captura-usb" src="https://github.com/user-attachments/assets/403a59c3-2b40-4ef9-a577-270c0a704bdb" /> 
<img width="320" alt="manager" src="https://github.com/user-attachments/assets/fd8c577c-5890-4fea-8507-f495573542c9" />

- **Overhauled USB Script:** Switch live between ADB, ADB+Network, Network Only, or Charge Only without restarting.
- **Built-in DHCP:** Your PC gets an address automatically (192.168.137.x).
- **Built-in WEB Manager:** Manage your console from any web browser! Easily navigate `/userdata`, queue bulk game uploads, fix permissions, and use the BIOS tab to validate and rename your system files.


## 🧠 Smart Memory Management (On-Demand SWAP)

The RG35XX has only 256 MB of RAM, which made some heavy ports impossible to run. While other OSes keep a swap file on all the time (wearing out the SD card), I took another approach:
 * Opt-in SWAP: You can use the SD Tool to create a swap partition on TF2. The system doesn't use it by default, to protect the card.
 * The [SWAP] Tag: If a specific port or game needs extra RAM, simply add [SWAP] to its name. The OS turns the swap memory on only while that game runs, and an icon in the list shows which ones use it.

Also I created a...

### SD Tool App
A brand new built-in app allows you to format, manage and create a SWAP in Slot 2 (TF2).

<img width="320" alt="imagen" src="https://github.com/user-attachments/assets/e65b775e-6ccb-41ee-94a7-935d2a37c6a1" />

## 🧰 Built-in Helper Apps

To make life easier, 4 standalone utilities are included:
 * Local Scraper: A lightweight Libretro scraper to download game screenshots directly on the device.
 * Video Player: A simple, highly functional VLC-based player for watching short series or videos.
 * Audio Player: Listen to your music with a dedicated battery-saving feature: you can turn the screen completely off while audio continues to play.
 * RetroAchievements: Download achievement sets for your games right on the console (via USB network), to play them offline later. See [RetroAchievements](#-retroachievements-offline-mode).

<img width="320" alt="MiniVideo Player" src="https://github.com/user-attachments/assets/959a16fe-b8fc-436b-8352-8f4f7532d958" /> <img width="320" alt="MiniMusic Player" src="https://github.com/user-attachments/assets/a2f0b022-8ad9-4113-a5b1-2618d16a225a" />

## 💾 After Flashing the SD Card

### Expand your SD card to its full size
A newly flashed card uses only the image's size, and the rest of the card sits empty. The SD Tool grows the ROMs partition so your games can use the whole card.

1. Press **MENU** to open the **Quick Menu**, then go to **Tools**.
2. Open the **System** folder and start **SD Tool**.
3. Choose **Expand SD1 Roms Partition** and press **A**.
   *If you don't see this option, your card is already at full size.*
4. The screen shows the **current size** and the **final size**. Press **A** to confirm, or **B** to cancel.
5. Wait for "Processing...", then press **A** when the console asks. It restarts.
6. On the next boot, the console is ready to play!
7. Done! To check, open **SD Tool** again. The expand option is gone.

## 🩺 When a Something Fails

If anything you start from MiaUI (a game, a port, an app or a tool) closes with an error a window opens over the list with:

* **The error code, in plain words**, and how long the program ran. For example *Code 139: the program crashed*, *Code 127: a file was not found* or *Code 137: usually not enough memory*.
* **The last messages the program wrote**, newest at the bottom. Scroll with the D-pad: up/down moves one line, left/right one page.

Press a button to close it, or **Y** to **save the log** to the SD card as `Profile/errorlogs/<date>_<game>.txt`.

> **For port makers:** the window relies only on the exit code. If your `launch.sh` runs more commands after the program, end it with the program's own exit code (for example save `$?` right after the program and `exit` with it), or errors will go unnoticed.

### How to report a problem
1. When the window appears, press **Y** to save the log.
2. Copy the file from `Profile/errorlogs/` to your PC, with the [WEB Manager](#-usb-networking--web-manager) over USB or with a card reader.
3. Open an issue on [GitHub](https://github.com/miaui-cfw/MiaUI-GPU-RG35XX/issues). Attach the log, and say which game/port and system it was and what you were doing when it failed.

## Contributing & Feedback
This project is a personal hobby and a labor of love for a handheld I truly enjoy. 

I've spent over two years refining it so that it works exactly the way I want it to. So user support is not provided. Clean Pull Requests are welcome, but for new features or major design changes, please fork the repository and build your own vision.

If you just want to say hi, show off your customized setup, or tell me you're enjoying MiaUI, I'd 🥰 to hear from you over on: [@dskywalk.eurosky.social](https://bsky.app/profile/dskywalk.bsky.social), [@dskywalk@masto.es](https://masto.es/@dskywalk) or [@D_Skywalk on reddit](https://www.reddit.com/user/D_Skywalk/).

## ❓ Frequently Asked Questions (FAQ)

_To push this tiny handheld to do such amazing things, we had to make some strict design decisions. We know this might require a little extra effort on your end to adapt your setup, but the performance we could get is worth it! ;)_

**Q: Can I use SD2 for ROMs? Can the OS merge ROMs from SD1 and SD2? Can I do X on SDx?**  
**A:** No. MiaUI expects all your ROMs to be on SD1. The second slot (SD2) is exclusively reserved for the On-Demand SWAP feature. Scanning and merging directories across two different SD cards adds overhead and slows down boot times. This OS is built to be fast, simple, and direct, so multi-SD ROM reading is not supported.

**Q: I have a large SD card in slot 2. Can I make a 2GB partition for SWAP and use the rest of the space for ROMs?**  
**A:** No. Because the system does not scan SD2 for games, any extra space there will remain unused by MiaUI. The SWAP size is fixed at 2GB (allocating more is actually counterproductive for performance). We highly recommend using an old, cheap, low-capacity SD card (like a 2GB or 4GB card) in slot 2, and saving your large, high-quality cards for slot 1.

**Q: Is HDMI out working?**  
**A:** No, but is not intentionally removed, is not something we use or it could be tested for me. However, HDMI introduces external displays with varying resolutions and known stability issues inherited from the base OS. A core goal of MiaUI is to avoid unnecessary CPU/GPU scaling calculations to maintain top performance. To achieve this, the entire UI and emulation architecture is strictly optimized to run at the handheld's native 640x480 screen.

### Testers
* Thx to ^Morgoth^, Ricco, Eric Magnus, Wolfenprey, dfernandezd, SamyJankins, ShinMetalSonic.
