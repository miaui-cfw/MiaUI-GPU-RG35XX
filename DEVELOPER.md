# RG35XX (MiaUI) Porting Notes: Hardware, PowerVR SGX and Pitfalls

These notes are for anyone porting a game or building an emulator core for the original RG35XX running MiaUI. They
start with what every port needs (build, `launch.sh`, controls, audio, memory, screen), go on to rendering and CPU
performance, and end with the rare, low-level problems and how they were solved.

Everything here was measured or found while porting Stardew Valley, Sonic Mania, The Binding of Isaac, Shipwright
(SoH), sm64coopdx, OpenTyrian, OpenOMF, PC Fútbol 4, Ultima III and Alone in the Dark, while building cores
(MorpheusCast, PPSSPP, DraStic, PCSX, MAME, parallel-n64, mupen64plus) and the minarch/minui GLES2 frontends, and
while rebuilding the kernel from source.

**Conventions:**
- **[M]**: measured on the device; the project it came from is in brackets.
- **[I]**: inferred. Consistent with the measurements and with how PowerVR works, but not isolated by a dedicated
  test.
- Timings are at **1.2 GHz** (MinUI's `CPU_SPEED_GAME`) unless stated otherwise.
- Platform facts are for the MiaUI source-built kernel (`workspace/src/kernel-rg35xx`). Lines that
  say "stock kernel" describe older cards, which differ where noted.

## Contents

**Part 1: Making a port**
1. [The device at a glance](#1-the-device-at-a-glance)
2. [Building](#2-building)
3. [The pak and its launch.sh](#3-the-pak-and-its-launchsh)
4. [Buttons and controls](#4-buttons-and-controls)
5. [Audio](#5-audio)
6. [Memory and swap](#6-memory-and-swap)
7. [Screen, vsync and frame pacing](#7-screen-vsync-and-frame-pacing)

**Part 2: Performance**

8. [Textures and uploads](#8-textures-and-uploads)
9. [Shaders](#9-shaders)
10. [Draw calls, benchmarks and budgets](#10-draw-calls-benchmarks-and-budgets)
11. [16-bit render targets: truncation and dither](#11-16-bit-render-targets-truncation-and-dither)
12. [CPU performance](#12-cpu-performance)

**Part 3: Low-level problems**

13. [GL driver traps](#13-gl-driver-traps)
14. [Display FIFO underflow (picture jumps sideways)](#14-display-fifo-underflow-picture-jumps-sideways)
15. [Hangs, crashes and kernel hazards](#15-hangs-crashes-and-kernel-hazards)
16. [Measurement toolkit](#16-measurement-toolkit)

[Appendix: GL extensions](#appendix-gl-extensions)

---

# Part 1: Making a port

## 1. The device at a glance

| Item | Value |
|---|---|
| SoC | Actions S500: quad Cortex-A9 (VFPv3 + NEON, **no VFPv4/FMA, no integer divide**), PowerVR **SGX544** |
| GPU / DDR [M] | SGX544 at **400 MHz** (GPU DVFS off), DDR at **468 MHz**. `pvrsrvkm` is built into the kernel |
| Panel | 640x480 at about **60.46 Hz**. `/dev/fb0` has **3 rotating** scanout buffers, at **16 or 32 bpp** per app (§7) |
| RAM | MemTotal **253,700 kB** (about 248 MB); about **205 MB free** after boot with MinUI idle [M]. **GPU memory is the same RAM** (§6) |
| Swap | **None by default**; a pak can turn it on (§6.3) |
| Graphics API | **OpenGL ES 2.0 only**, GLSL ES 1.00 (§13.1) |
| SDL | The device runs **SDL 2.28.4** (`mali-fbdev` video); the SDK has **2.24.2** headers (§2) |
| Input | One gamepad (`/dev/input/event1`, no analog sticks) + the POWER key (`event0`) (§4) |
| Audio | Stereo codec at **44.1 kHz** (§5) |
| CPU clock | Ports run at **1.2 GHz**. Never 1.488 GHz (§15.1) |

---

## 2. Building

- **Toolchain:** the Docker images `koriki-toolchain` and `koriki-soh`: Debian 12 + the public Batocera RG35XX SDK
  in `/opt/rg35xx` (buildroot GCC 12.2, armhf; SDL2, GLES2/EGL and more in the sysroot), plus CMake and Ninja.
- **Always pass the CPU flags:** `-marm -mcpu=cortex-a9 -mfpu=neon-fp16 -mfloat-abi=hard`. A CMake build with only
  `CMAKE_C_COMPILER` set (no toolchain file) targets generic armv7-a with VFPv3-D16: **no NEON and no Cortex-A9
  scheduling** [M Mania].
- **Optimisation:** `-O3` + LTO (+ PGO where you can) is the safe gain (+10% in GPGX). Check it: QuickJS was no
  faster at `-O3` than `-O2` [M Ultima III].
- **No `-ffast-math` / `-Ofast` in emulators or script engines.** It removed the FPU NaN checks in mupen64plus,
  changed float timing in MAME, and JS numbers must stay IEEE-exact.
- **SDL version:** the device loads `/usr/lib/libSDL2-2.0.so.0.2800.4` (2.28.4), but you compile against the SDK's
  **2.24.2** headers. Use the 2.24 API; anything newer needs `SDL_VERSION_ATLEAST` plus a runtime check.
- **Strip release binaries:** sm64coopdx went from 83 to 51 MB. Keep an unstripped `-g` twin for `addr2line` (§16).
- **32-bit traps:**
  - A 32-bit non-PIE build's `brk` heap sits below `0x10000000`. Code that treats low addresses specially
    (libultraship's segmented addresses) breaks: link with `-Wl,-Ttext-segment=0x10000000` [M SoH].
  - Data shipped pre-built for 64 bits (pre-assembled pointer tables) must be regenerated for 32 bits
    [M sm64coopdx: the sound banks crashed the game].

---

## 3. The pak and its launch.sh

A port is a folder `Ports/<Name>.pak/` with a `launch.sh`. MinUI runs it with `sh`; when it ends, MinUI comes back.
The template below covers what every port needs; each line is explained in the section it points to.

```sh
#!/bin/sh
GAMEDIR="$(dirname "$0")"
cd "$GAMEDIR"

export SDL_GAMECONTROLLERCONFIG="$(cat "$GAMEDIR/gamecontroller.txt")"   # §4.4
overclock.elf $CPU_SPEED_GAME                                            # 1.2 GHz; never CPU_SPEED_PERF (§15.1)
# fbdepth 16                                                             # optional: a 16-bit window (§7.4)

./game
exit $?                                                                  # §3.1
```

### 3.1 Exit codes and the error window

MinUI shows an error window (code, plain-language reason, the program's last output, Y saves it to
`Profile/errorlogs/`) whenever a launch returns **anything but 0**. It only sees the code `launch.sh` returns, so:
- Make the game's exit code the script's exit code. If commands run after the game (cleanup, `D01swap stop`), save
  `$?` right after the game and `exit` with it at the end (example in §6.3).
- A clean quit must return 0, or the player sees an error every time.

### 3.2 Rules every MiaUI port follows

- **A (right) confirms, B (bottom) goes back**, in every menu (§4.4).
- **Open audio in stereo at 44.1 kHz** (§5).
- **Pace with vsync**, never with a busy-wait (§7.2).
- **Sleep when idle.** A menu waiting for a button should block on input or the next timer: PC Fútbol 4 and
  Ultima III idle at **about 1.5% of one core**.
- **Leave the screen black when you exit** (§7.3).
- **Save on a normal quit.** POWER+MENU powers the console off without telling the port (§4.3).

---

## 4. Buttons and controls

### 4.1 If the buttons don't respond

It is almost always one of these:
1. **No `SDL_GAMECONTROLLERCONFIG`.** SDL doesn't know the "RG35XX Gamepad" as a GameController, so a game that uses
   the GameController API (most modern ports) sees no pad at all [M Mania].
2. **The game expects the D-pad on a hat or on axes.** Here it is 4 buttons (b13-b16); the pad has no axes, no hat
   (`ABS=0`) and no analog sticks.
3. **The game expects a keyboard.** PortMaster ports rely on `gptokeyb` to turn pad presses into keys; MiaUI doesn't
   have it. Those ports need their input code changed, or a key mapper of your own.
4. **The game reads `/dev/input/js*`.** There is no joydev: only the evdev nodes exist (`/dev/input/event0`,
   `event1`).
5. **The variable is set but not exported**, set after the binary starts, or read from a path relative to another
   working directory.

### 4.2 The hardware

[M kernel, `/proc/bus/input/devices`]
- `/dev/input/event1` "RG35XX Gamepad" (`gpio-keys-polled`): every button except POWER. SDL GUID
  `19000000010000000100000000010000`.
- It is **polled every 10 ms** (kernel patch 0031; 20 ms on the stock kernel). A press can reach the game up to
  10 ms late: count it when you tune input latency (§7.2).
- `/dev/input/event0` "atc260x_onoff": only POWER (`KEY_POWER`, 116).
- The face buttons are laid out the Nintendo way: **A right, B bottom, X top, Y left**.
- No analog sticks, no L3/R3, digital L2/R2.
- Rumble is a sysfs motor, `/sys/class/power_supply/battery/moto` (0-100), not an input device.

| Button | evdev code (`event1`) | SDL joystick button | MinUI `JOY_*` |
|---|---|---|---|
| A (right) | 304 `BTN_SOUTH`/`BTN_A` | b0 | `JOY_A` |
| B (bottom) | 305 `BTN_EAST`/`BTN_B` | b1 | `JOY_B` |
| X (top) | 307 `BTN_NORTH`/`BTN_X` | b2 | `JOY_X` |
| Y (left) | 308 `BTN_WEST`/`BTN_Y` | b3 | `JOY_Y` |
| L1 / R1 | 310 / 311 | b4 / b5 | `JOY_L1` / `JOY_R1` |
| L2 / R2 | 312 / 313 | b6 / b7 | `JOY_L2` / `JOY_R2` |
| SELECT / START | 314 / 315 | b8 / b9 | `JOY_SELECT` / `JOY_START` |
| MENU | 316 `BTN_MODE` | b10 | `JOY_MENU` |
| VOL+ / VOL- | 317 / 318 | b11 / b12 | `JOY_PLUS` / `JOY_MINUS` |
| D-pad up / down / left / right | 544 / 545 / 546 / 547 | b13 / b14 / b15 / b16 | `JOY_UP`... |
| POWER | 116 `KEY_POWER` on `event0` | none (not on the pad) | `BTN_POWER` (evdev) |

The codes come from the device's key bitmap. SDL numbers the buttons in code order, which gives the b column;
MinUI's `workspace/src/platform/platform.h` uses the same numbers.

### 4.3 Buttons the system already uses

`keymon.elf` reads both devices all the time, whatever is running:
- **VOL+ / VOL-**: system volume (repeats while held).
- **MENU + VOL+/VOL-**: screen brightness.
- **POWER + MENU**: immediate power-off (`shutdown`). The running port gets **no signal**: rcK only stops MinUI, then
  `/userdata` is unmounted or remounted read-only under the port. It is a rescue for hangs; a port can't save there.

So:
- Don't map VOL+/VOL- (b11/b12) as game buttons such as `leftstick`/`rightstick`: every press also changes the
  volume. Avoid MENU+VOL combos for the same reason.
- MENU alone is free for the game (a pause or quit menu).
- While a port runs, nothing handles a short POWER press (MinUI and minarch handle sleep only for themselves). A
  port that wants it reads `KEY_POWER` from `event0`.

### 4.4 SDL_GAMECONTROLLERCONFIG

SDL's GameController names follow Xbox positions (A bottom, B right, X left, Y top), so there are two ways to map
this pad:

| Mapping | Line (after `RG35XX Gamepad,`) | Use it when |
|---|---|---|
| **By label** | `a:b0,b:b1,x:b2,y:b3` | Default. SDL "A" is the button printed A. A game that confirms with SDL A (most do) then confirms with the right button, as MinUI does |
| **By position** (Xbox) | `a:b1,b:b0,x:b3,y:b2` | The game shows Xbox-position prompts you want to match. Then flip confirm/back in the source so A (right) still confirms. Isaac and Sonic Mania do this |

Stardew ships a mix (`a:b0,b:b1,x:b3,y:b2`: A/B by label, X/Y by position) to fit its own prompts. Whatever you
choose, **A (right) must confirm and B (bottom) must go back.**

The full by-label line (put it in `gamecontroller.txt` next to `launch.sh`, as in §3):

```
19000000010000000100000000010000,RG35XX Gamepad,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,guide:b10,dpup:b13,dpdown:b14,dpleft:b15,dpright:b16,platform:Linux,
```

- `export` it, and set it **before** the binary starts.
- One line is enough. A port that ships the whole community database can use `SDL_GAMECONTROLLERCONFIG_FILE`
  instead, but must keep the RG35XX line in it.
- **SDL 1.2 games** match the line by **name** (the GUID is ignored), and with a big database they call
  `SDL_JoystickName()` once per line, each opening the device (~50 ms): a multi-minute start-up. Ship one line
  [M UFO50 runtime].
- A game that reads the raw joystick (not the GameController API) ignores the variable and needs the b numbers from
  §4.2 in its own config.
- To check what the game sees, inject presses into `event1` (§16) and log the game's SDL events in a debug build.

---

## 5. Audio

- **Open 44.1 kHz stereo.** The codec runs at 44.1 kHz itself; ALSA's default device takes S32 through `plug` and
  `softvol`, so the system volume applies [M Ultima III].
- **Buffers:** 2 periods of 512 frames (23 ms) played without underruns [M Ultima III]; 1024 frames also works
  [M OpenOMF].
- **Mono:** kernels before MiaUI #25 (and the stock kernel) played mono at **twice the speed** (atc2603c codec, SDL alsa). Kernel patch 0030
  fixed it (the codec accepts only stereo and ALSA converts mono). If the port must also run on older cards, open
  stereo and duplicate mono yourself. To verify, read `hw_ptr` from `/proc/asound/card0/pcm0p/sub0/status` twice:
  the delta per second must equal the sample rate.
- **Don't resample on the main thread with SDL.** `SDL_ConvertAudio`'s sinc resampler took about **12 ms per sound
  effect**, a dropped frame per hit. Resample linearly or offline [M OpenOMF].
- **Cost:** SDL's audio thread with a small mixer took about 2.4% of a core, and SDL's ALSA hotplug poller 0.4%
  [M Ultima III]. Heavy synthesis is another matter: OpenTyrian uses about 23% of a core, most of it the OPL3 emulation [M].

---

## 6. Memory and swap

### 6.1 The budget

- About **205 MB free** right after boot, out of 253,700 kB [M kernel]. The stock kernel had 237 MB total and
  about 199 MB free.
- **The lowmemorykiller** kills the foreground app when free memory falls below **6 MB** (`minfree`
  1536,2048,4096,16384 pages for adj 0,1,6,12) [M]. On the stock kernel that happened at about **178-183 MB RSS**;
  the current kernel leaves 10-16 MB more, so re-measure before counting on it.
- **Textures and render targets are system RAM** and count in the process's RSS (the `/dev/dri/card0` mapping).
  Sizes are in §8.1.
- **`/tmp` is tmpfs**: files there use RAM too.
- **Streamed data is free:** data read with `fread` sits in the page cache, which is reclaimable and not in RSS.
  Don't load whole data packs into memory [M Mania].
- **Watch the peak, not the average:** the LMK acts on transients. The biggest transient source is the driver's
  ghost copies of textures (§8.4): they were the real cause of every LMK kill in Isaac.

Reference footprints [M]: Sonic Mania 58-72 MB RSS; OpenOMF 21 MB; OpenTyrian 18 MB; Ultima III 17-19 MB; Isaac's
GPU memory alone 52-57 MB at 16 bits.

### 6.2 Reading memory use

- `/proc/<pid>/smaps`: the `/dev/dri/card0` mapping is GPU memory.
- Log free memory after each GPU operation to catch ghost copies.

### 6.3 Swap for ports that need more RAM (`[SWP]` paks)

Swap is off unless a pak asks for it. Two parts, and **both** are needed:
1. **The tag in the pak's folder name:** `[SWP]` (MinUI also accepts `[SWAP]`, `(SWP)` and `(SWAP)`), e.g.
   `Ports/Balatro [SWP].pak`. It is only a marker: MinUI draws the swap icon next to the name, so the player knows
   the game needs the second card. It turns nothing on.
2. **The pak's `launch.sh`** calls `/etc/init.d/D01swap start` before the game and `/etc/init.d/D01swap stop` after
   it.

What `D01swap start` does (`skeleton/SYSTEM/etc/init.d/D01swap`):
- Loads `zram.ko` (a module, so it takes no RAM until a `[SWP]` game runs) and turns on a **64 MB zram** swap first.
  busybox `swapon` has no `-p`, and each new swap gets a lower priority, so the compressed RAM is used before the
  SD card.
- Then turns on every swap partition on the **second SD card** (`/dev/mmcblk1p1`..`p5`, slot TF2). The player
  creates it with the **SD Tool** app (Quick Menu → Tools → System). The SD only takes what overflows zram.
- Returns **0** when both are on, **1** when there is no swap partition on TF2 (zram is undone too), **2** when the
  TF2 swap is on but zram failed.
- `stop` turns both off and unloads zram.

Template (it keeps the game's exit code for the error window, §3.1):

```sh
if /etc/init.d/D01swap start > /dev/null 2>&1; then
    overclock.elf $CPU_SPEED_GAME
    ./game
    status=$?
else
    msg.elf --error \
      title="[ ERROR CRITICO ]\nNO SE DETECTÓ MEMORIA SWAP" \
      text="Este juego requiere memoria RAM adicional.\n\nPor favor, inserta una tarjeta SD con\nuna partición SWAP configurada en\nla ranura TF2." \
      delay=10
    status=1
fi
/etc/init.d/D01swap stop
exit $status
```

Swap on the SD card is slow and wears the card: treat it as a safety margin for peaks, not as extra RAM to design
for.

---

## 7. Screen, vsync and frame pacing

### 7.1 The panel and fb0

- 640x480 at about **60.46 Hz**, not 60 [M AITD].
- `/dev/fb0` holds **3 scanout buffers** (fb0 offsets 0/480/960, kernel patch 0026); GL flips rotate through them.

### 7.2 Vsync and pacing

- **The swap blocks until the vblank.** Batocera SDL 2.28.4's mali-fbdev driver waits for the display's (OWL)
  vsync on every swap.
  - A frame that misses the 16.5 ms slot waits for the next one: vsync **quantises to 60 or 30 fps**. Lock to 30 or
    60; don't hover in between [M Stardew: farm 50 fps uncapped → 30 fps with vsync].
  - **Never busy-wait** for pacing on top of vsync. It burns a core and the battery, and causes double-gating
    drops [M Mania].
- **Late render** [M Isaac]: poll input until about 8 ms before the vblank, then render. It cuts input latency
  without missing the swap. Add the pad's own 10 ms polling (§4.2).
- **Call `glFinish()` before the swap** [M AITD] (about 1 ms here). mali-fbdev waits for the vsync and then calls
  `eglSwapBuffers`; the PVR flip happens when the GPU finishes, wherever the scan is. With `glFinish` first, the
  flip lands in the blanking.
- **Game clocks:** a clock counting whole 1/60 s ticks gets a 0-tick frame every ~2.2 s on a 60.46 Hz panel (a
  visible stall). Lock the game to one tick per refresh, or accumulate fractions [M AITD].
- **Odd game rates don't fit the panel.** A 34.8 Hz DOS timer shows as an uneven 2/1 refresh cadence
  (micro-stutter), and there is no 70 Hz mode. Lock the tick to 1 or 2 refreshes (OpenTyrian: an even 30 fps at
  Normal speed) and offer the original timing as an option [M OpenTyrian].

### 7.3 Leave the screen black on exit

[M Ultima III] When the GL context ends, the display pans back to fb0's first buffer. That buffer may still hold an
old frame (a menu), which stays on screen until MinUI draws. Before destroying the window, **clear and swap 3
times** so every buffer is black (an optional fade first). Ultima III, OpenTyrian and OpenOMF do this.

### 7.4 Window format: 16 or 32 bits

The display scans fb0 at 16 or 32 bpp, and the GPU renders the window in that format.
- **fb0 at 32 bpp** (MinUI, its tools, minarch `--32bits`/`--gl`): only 8888 EGL configs exist. Asking for 565
  still gives an **8888** window, at no cost.
- **fb0 at 16 bpp** (minarch's default path, `--gl565`): only **565** configs exist; ask for 565. The display then
  reads **half the memory traffic**, which also makes display underflows rare (§14).
- **Switching:** a native app calls `fbdepth_set()` (`workspace/src/platform/fbdepth.h`) **before** creating its GL
  window; a port runs `fbdepth 16` in `launch.sh` before the game, and nothing after (MinUI sets its own depth when
  it starts). The switch is refused while another GL client is alive, and with the stock GPU module (it needs the
  source-built kernel's `pvrsrvkm`, `/sys/module/pvrsrvkm/parameters/fb_reinit` = 1, or the patched vendor module).
  `MIAUI_FB_DEPTH=16|32|keep` overrides the platform layer's choice.
- Ask for no depth and no stencil unless you need them.

### 7.5 Draw into the window

Render the game straight into the window, not into a full-screen render target that is then copied to the window.
A full-screen FBO drawn every frame caused display underflows in AITD; drawing into the window removed them (§14).
Keep render targets for one-off copies (menu backgrounds, thumbnails) and for effects that need them.

### 7.6 Fades

**Palette fades flicker on a GPU renderer** [M AITD]: the new scene's palette is set before the first dark step is
presented, giving one full-bright frame. Fade the finished image instead (a shader multiplier).

---

# Part 2: Performance

## 8. Textures and uploads

### 8.1 Sizes

| Surface | RGBA8888 | RGB565 / RGBA4444 / RGBA5551 |
|---|---|---|
| 640x480 (the screen) | 1.2 MB | 0.6 MB |
| 1280x960 (a 2x render target) | 4.9 MB | 2.5 MB |
| 2048x2048 atlas page | 16 MB | 8 MB |
| 512x512 atlas page | 1 MB | 0.5 MB |

All of it is system RAM (§6.1). Stardew's title screen used about 25 MB of 32-bit textures before the switch to
16-bit [M].

### 8.2 Choosing the format

Choose by the alpha channel at load time (Stardew's `Tex16`):
- Every pixel opaque: **RGB565**.
- Alpha only 0 or 255: **RGBA5551**.
- Any partial alpha: **RGBA4444**.

Keep 8888 only for assets with smooth gradients that band visibly (light halos, large panel and dialogue art), and
measure the memory first. When converting 8 bits to N bits **on the CPU, round**: `(v * N + 127) / 255`. Don't
shift.

**Render targets:** RGB565 for opaque layers (the world); RGBA4444 only for a layer that needs alpha (a UI layer
composited over the world). On the SGX a 4444 target is an **unsized `GL_RGBA` + `GL_UNSIGNED_SHORT_4_4_4_4`**
texture attached to an FBO; that works under ES 2.0. 16-bit targets have a precision quirk: §11.

### 8.3 16-bit vs 32-bit speed

**Sampling static textures:** at the sizes 2D games use, 32-bit costs no frame rate, only memory.
- Stardew kept 4 UI and lighting sheets at RGBA8888: farm 50.2 vs 50.1 fps uncapped, inventory 39.2 vs 39.2,
  **+5.2 MB RSS** [M Stardew].
- A static 32-bit bezel overlay (1.2 MB vs 0.6 MB sampled per frame) added **14-66 µs per frame** of GPU wait, with
  no change in fps [M minarch].

**Uploading every frame:** 16-bit wins (half the bytes, no CPU conversion).

| Upload | Time per frame |
|---|---|
| 565 frame, 300 KiB [M minarch, PS1] | 0.81 ms (about 370 MB/s) |
| 565 frame, 570 KiB [M minarch, PS1] | 2.34 ms (about 245 MB/s) |
| Full UI layer, 750 KiB [M minarch, old CPU UI] | 5.2 ms |

- Budget **about 250-370 MB/s** for `glTexSubImage2D`.
- Upload only what changed: dirty rows took PCF4's menus from 8 to 3-5 ms per changed frame [M].

### 8.4 Ghost copies: never upload into a texture in use

[M Isaac, Mania, OpenTyrian] When you upload into a texture that a frame still in flight samples, the driver
**copies the whole texture** and keeps the copy until that frame has been swapped.
- Isaac with 2048² 16-bit atlas pages (8 MB each): one run-start frame stacked **50-70 MB** of copies, the real
  cause of every LMK kill.
- **Atlases:** use small pages (**512²**, 512 KB); assets that don't fit get their own texture.
- **Streaming frames** (a software renderer's output, video): **rotate 3 textures**, so an upload never lands in a
  texture in use. Mania, OpenTyrian, OpenOMF, PCF4 and Ultima III do this.

### 8.5 Creating a texture costs more than filling it

[M PPSSPP, 2026-12-17] A new texture object is expensive: the `glTexImage2D` itself, and then the driver converts
("twiddles") the texture on the **first draw** that uses it.
- GTA's credits built about 2.5 new RGBA8888 textures a frame (1 MB). `glTexImage2D` took 6.7 ms and the 5 draws
  that first used them 9.6 ms (about 1.9 ms each), out of a 23 ms frame. The render thread also spent half its time
  in the kernel (about 120 `mmap2` a second, about 0.57 ms each).
- **Recycling the texture object** (`glTexSubImage2D` into a spare of the same size and format) took those draws to
  0.8 ms: 42.6 → **58-60 fps**, identical image.
- Halving the bytes instead (565/5551/4444) but still creating a new object per change gave only about 49 fps.

Rules:
- Create textures at load time, not in the frame loop.
- When an engine must make textures on the fly, keep a small pool of spare objects and refill one with
  `glTexSubImage2D` rather than delete + create.
- Only reuse an object whose last use was in an **earlier frame**, or the ghost copy of §8.4 comes back.

### 8.6 CPU-side conversion traps

- **SDL_Renderer's GLES2 driver has no RGB565 texture format.** It converts every frame to 32 bits on the CPU, then
  the driver ghost-copies the texture (§8.4): about **25% of a frame** [M Mania]. Replace it with a direct GLES2
  path: `GL_RGB` + `GL_UNSIGNED_SHORT_5_6_5`, 3 rotating textures, one quad.
- **Palettised software renderers:** apply the palette on the CPU into a 565 buffer at the native resolution (e.g.
  320x200) and let the GPU scale it [M OpenTyrian, OpenOMF, PCF4].
- **Video:** upload Y/U/V as 3 `GL_LUMINANCE` planes and convert in the shader, with decoding on a worker thread:
  2.5 ms a frame instead of 15 ms [M Mania].
- **SDL software blits into RGBA4444 have no fast paths:** a text row 5.5 ms, a 565→4444 background 33 ms, a
  thumbnail 30-37 ms [M minui]. Draw UI on the GPU instead.

---

## 9. Shaders

### 9.1 Measured cases

| Case | Result |
|---|---|
| One "uber" fragment shader (discard plus colour-transform and ink branches), about 50 quads per frame [M Isaac] | **36 ms of GPU per frame**: 21 fps |
| The same scene with 4 specialised programs (multiply / colour transform / ink / alpha-test mask, chosen per quad) [M Isaac] | **about 0.1 ms of GPU per frame**: 60 fps locked |
| Full-screen 2x2 dither computed from `gl_FragCoord` (`mod`/`floor` maths) [M Stardew] | Title fell to **21.7 fps** (about 2.5x the GPU time of the texture version) |
| The same dither from a vertex varying plus a 2x2 texture lookup [M Stardew] | Title at **40 fps** (55 fps with no dither) |
| Rice shader programs compiled at runtime [M mupen64plus] | **15-30 ms** per new program: a hitch |
| Dreamcast per-pixel fog (`log2`, `pow`, `floor` + a dependent fog-table read), Ikaruga at 640x480 [M MorpheusCast] | Fog off: **24 → 34 fps** (about 11 ms of GPU per frame), the same gain at 320x240. `pow(2.0, e)` → `exp2`: no change (the compiler folds it); the dependent read is the likely cost |

### 9.2 Rules

1. **Specialise programs; never ship an uber shader.** One program per combination, chosen on the CPU: a program
   switch costs far less than every branch on every pixel. Avoid `discard` in ordinary drawing; keep alpha-test
   programs for the passes that need them, such as stencil masks [M Isaac].
2. **Move maths to the vertex shader.** A quad has 4 vertices and thousands of pixels; pass results as `varying`s
   (interpolated in fixed-function hardware).
3. **Use a texture as the lookup table**, not ALU code: patterns, ramps, palettes, dither matrices.
4. **Never derive screen-space data from `gl_FragCoord`.** Build it in the vertex shader:

   ```glsl
   // vertex shader: pixel position / 2, so a 2x2 REPEAT texture tiles once every 2 pixels
   uniform vec4 rg_vp;                       // rg_vp.xy = viewport size / 2
   varying vec2 vDither;
   ...
   vDither = (gl_Position.xy / gl_Position.w * 0.5 + 0.5) * rg_vp.xy;
   ```

   Declare the varying `highp` in the fragment shader (`#ifdef GL_FRAGMENT_PRECISION_HIGH`): at `mediump` the
   coordinate loses precision at 1280 px or more.
5. **Compile every program at load time.** Draw one throwaway triangle with each so the driver finishes compiling
   before gameplay. `OES_get_program_binary` works, but a program loaded from a binary rendered **up to about 9% of
   pixels 1/255 off** [M mupen64plus]: use the binary cache only where bit-exact output doesn't matter.
6. **Cache uniforms on the CPU.** Keep "last value set on this program" per program and skip `glUniform*` when it
   hasn't changed.

### 9.3 Why [I]

- **Non-dependent texture reads are fetched ahead.** The SGX (USSE) issues a read whose coordinate is an unmodified
  varying **before the fragment program starts**, hiding the latency. A coordinate computed in the shader (a
  "dependent read") or any `gl_FragCoord` maths must run on the ALUs first.
- **GLSL ES 1.00 has no integer operations.** `mod`, `floor`, `fract` are float sequences of several instructions;
  at 1280x960 (1.2 Mpx per layer) a few instructions per pixel cost milliseconds.
- **Branches and `discard` break the TBDR's hidden-surface removal and early-Z**, and divergent branches run both
  paths.

---

## 10. Draw calls, benchmarks and budgets

### 10.1 Measurements

| Measurement | Value |
|---|---|
| SpriteBatch farm scene: 1340 sprites in 130 draw calls [M Stardew] | `End` 5.2 ms = `glDrawElements` 2.1 + vertex attrib setup 0.9 + state 0.7 + rest. **Per draw call: about 16 µs of `glDrawElements`, 7 µs of attrib setup, 5 µs of state** |
| Client-side vertex arrays vs a streaming VBO for those dynamic quads [M Stardew] | `End` 5.2 ms vs 9.5 ms: client arrays win (Isaac used one orphaned VBO fine at low quad counts: measure) |
| Draw-key sorting to cut state changes [M Stardew] | No gain |
| Full farm frame [M Stardew] | About 18 ms CPU (update 5.5 + draw 12.5): CPU-bound, so 30 fps with vsync |
| Two 1280x960 16-bit targets + halving to 640x480, layered 2D title [M Stardew] | GPU-bound, about 44-55 fps uncapped |
| Trivial 2D shader, about 50 quads [M Isaac] | About 0.1 ms GPU |
| Lean GLES2 present: one 565 upload + one quad + swap [M minarch] | About 0.26 ms + the upload |
| Full-screen 2D (Mania 320x240 at 2x, OpenOMF/OpenTyrian at 640x400) [M] | Composition + present about 1-1.3 ms per frame |
| N64 Rice at 640x480 vs 320x240 [M parallel-n64] | Same speed: not fill-bound at these loads |
| sm64coopdx outdoors [M] | About 31 fps with the CPU 70% idle: geometry and fill are GPU-bound |
| Core FBO trims on MorpheusCast, Ikaruga 640x480 [M minarch] | Discarding depth/stencil each frame + sizing the FBO to the frame (640x640 → 640x480): about +0-10% (24.5-24.9 → 27.3 fps in the busiest windows); an RGB565 colour target about +0-7% more; nothing at 320x240 |

### 10.2 Budget for a 60 fps 2D game

- Under **about 100 draw calls** per frame.
- **About 1-2 full-screen layers at 1280x960** (fewer at 32 bits). A 640x480 16-bit layer costs about a quarter of
  a 1280x960 one: render at 2x only if the art or the dither averaging (§11.2) needs it.
- Upload **under 300 KiB per frame** (§8.3).
- Specialised shaders, no full-screen `discard` (§9).

---

## 11. 16-bit render targets: truncation and dither

Read this if gradients, fades or blended areas in a 16-bit target look darker and more banded than on PC.

### 11.1 The SGX truncates [M Stardew]

Writing a fragment into a 16-bit target **truncates** each 8-bit channel value instead of rounding it:

```
level = v8 >> (8 - bits)          bits = 5/6/5 for RGB565, 4 for RGBA4444, 5/5/5/1 for RGBA5551
read back as  level / (2^bits - 1)
```

The read-back is exact; the write floors. The error is `read8 - v8`, with `read8 = level * 255 / N`:

| Target | 8-bit values per level (`bin`) | Error range |
|---|---|---|
| 4-bit (4444) | 16 | from `k - 15` to `k` (k = level 0..15) |
| 5-bit (565 R/B) | 8 | about `0.23k - 7` to `0.23k` |

- Shadows and mid-tones come out **darker**: up to -15 of 255 at 4 bits. Only the top levels can come out lighter.
- **Exact levels survive**: a texel already on a level (a 16-bit texture drawn 1:1) is written back unchanged, so
  16-bit copies between targets are lossless.
- **Any computed value truncates**: blending, tinting, alpha, linear filtering and fades all land between levels
  and round down.

How it was measured: draw known float values into a 16-bit FBO, read back with `glReadPixels` through a 32-bit FBO,
compare with `v8 >> (8 - bits)`. Re-measure on any other GPU or driver.

### 11.2 Shader correction: centre values in the truncation bins

Let `N = 2^bits - 1` and `bin = 2^(8 - bits)`. For the stored level to be an unbiased quantisation of `in`, the
shader must output an 8-bit value inside the target bin:

```
v8 = bin * (in * N + d) - 0.5        d = dither offset in [0, 1)
out = v8 / 255
    = in * (bin * N / 255) + d * (bin / 255) - 0.5 / 255
```

The `-0.5` absorbs the float-to-8-bit conversion, so the value lands inside the bin and not on its edge.

**Ordered 2x2 dither** (as shipped): `d = (t + 0.5) / 4` for Bayer `t = [[0,2],[3,1]]`, stored as a 2x2
`GL_LUMINANCE` texture with `NEAREST` filtering and `REPEAT` wrapping. The bytes `{32, 160, 224, 96}` equal
`(t * 64 + 32) / 255`, i.e. `(t + 0.5) / 4 * 256/255`, which makes the dither constant `bin / 256`:

```glsl
uniform sampler2D rg_dtex;   // 2x2 Bayer, unit 1
uniform vec4 rg_scale;       // per channel: bin * N / 255
uniform vec4 rg_dither;      // per channel: bin / 256
uniform vec4 rg_dbias;       // per channel: -0.5 / 255
...
gl_FragColor = c * rg_scale + (texture2D(rg_dtex, vDither).xxxx * rg_dither + rg_dbias);
```

`vDither` comes from the vertex shader (§9.2 rule 4).

| Target | Channel bits | scale | dither | bias |
|---|---|---|---|---|
| RGBA4444 | 4,4,4,4 | 16*15/255 = 0.941 | 16/256 = 0.0625 | -0.00196 |
| RGB565, R and B | 5 | 8*31/255 = 0.973 | 8/256 = 0.03125 | -0.00196 |
| RGB565, G | 6 | 4*63/255 = 0.988 | 4/256 = 0.0156 | -0.00196 |

- The 4 stored levels of a 2x2 cell average to `in * N` in quarter steps: about **2 more bits per channel** once
  the cell is averaged.
- Exact levels come back unchanged: no noise on flat art.
- Alpha is dithered too (4444). Leave it alone (scale 1, dither 0, bias 0) if alpha must stay exact.
- **Make it average out:** render at **2x** and halve with one **linear** sample per 2x2 block (Stardew: 1280x960
  targets onto the 640x480 window). Each output pixel is then the mean of one Bayer cell and the pattern disappears.
  At 1:1 it stays visible as a fine checker.
- **Without dither** [I]: `d = 0.5` rounds to nearest, i.e. `in * scale + (bin * 0.5 - 0.5) / 255`. That fixes the
  darkening at no texture cost, but not the banding.
- **Cost:** use the dithered program only while a 16-bit target that needs it is bound, and a plain twin elsewhere.
  Title (a dithered full-screen UI layer at 1280x960): 55 → 40 fps uncapped; inventory over the farm: 46 → 39; the
  farm HUD about 0.8 ms per frame [M Stardew].

### 11.3 GL_DITHER (hardware dither)

GL_DITHER is **on by default** in GLES 2.0.

- **On RGB565 targets: free and good** [M Stardew]. No measurable cost; it visibly breaks up banding, and after the
  2x linear halving it reads as smooth gradients. Use it for opaque 565 layers instead of a shader dither.
- **On RGBA4444 targets: turn it off** [M Stardew]. It does act on 4444 and leaves a **high-frequency checker grain**
  on real content (checker energy 0.6-0.7 vs about 0 with the shader dither alone), and it fights the shader dither.
  Why [I]: its amplitude is one LSB (17 of 255 at 4 bits); it isn't anchored to the 2x2 cell the halving averages;
  and it dithers alpha, which then modulates the layer when composited.

Shipped policy (track the state on the CPU; toggle only when the target changes):

```
bind target:
  RGB565 target   -> glEnable(GL_DITHER),  plain shaders
  RGBA4444 target -> glDisable(GL_DITHER), shader dither (§11.2)
  8888 / window   -> glDisable(GL_DITHER)  (no effect at 8 bits; keep the state predictable)
```

---

## 12. CPU performance

- **No hardware integer divide.** `__divsi3` was 7% of a frame [M Mania], and per-pixel division 37% of the CPU
  [M OpenOMF]. Use reciprocal multiplies (Mania's `FastDiv` is exact for `0 < d < 1024` and
  `|x| < 2^30`), lookup maps or shifts.
- **Keep per-pixel working sets small.** A 384 KB framebuffer thrashed the cache [M OpenOMF]. `__builtin_prefetch`
  made Mania 0.3 ms slower.
- **Look for big memsets and copies per frame.** Mania zeroed ~330 KB of 3D buffers several times a frame (9% of
  the CPU); AITD zeroed ~900 KB per 3D model drawn (45% of the CPU, and the cause of its display glitches, §14). A
  profile by caller finds these in minutes (§16).
- **No VFPv4.** A `vfma` from a JIT is SIGILL; use `vmla` [M flycast].
- **GCC 12 scalarises NEON float compares.** Without `-ffast-math`, `vcgeq/vcgtq/vcleq/vcltq_f32` (and the 64-bit
  forms) become 4 VFP compares + `vmrs` each, every lane through a core register. `vceq`, `vadd`, `vmul`, `vsub` are
  fine.
  - Use inline asm (`vcge.f32 %q0, %q1, %q2`, constraint `w`). PPSSPP's bounding-box culling went from 1102 to 378
    instructions and from 8.4 to 5.1 ms/frame [M PPSSPP].
  - `vgetq_lane_f32` feeding VFP ops also goes through core registers: pin the operands to q0-q7 and use their s
    registers in asm.
  - To check: grep the `-S` output (built without LTO) for `vmrs`.
- **VFP d8-d15 are callee-saved.** Hand-written NEON that clobbers them silently corrupts the caller's doubles
  [M PCSX]. Wrap foreign code with `vpush`/`vpop {d8-d15}` (about 6 ns).
- **CPU 0 loses ~4.6 ms every 2.000 s** to kernel work [M AITD, 4 busy-loops, MinUI parked]. Pin game threads to
  CPUs 1-3 (`sched_setaffinity` before creating threads).
- **Use the other cores.** Most games are single-threaded and leave 3 cores idle: moving work such as video
  decoding to a worker thread paid off (Mania's FMV: 15 → 2.5 ms a frame) [M Mania].
- **Software rendering is expensive:** a 2D software renderer can easily take 2/3 of a frame [M MAME bigfight].
  Hoist per-row and per-tile lookups before reaching for the GPU.

---

# Part 3: Low-level problems

## 13. GL driver traps

### 13.1 What ES 2.0 on this driver doesn't have

- No ES3, no VAO in core (only `OES_vertex_array_object`), no MRT, no `glPolygonMode`, no texture border or LOD
  bias.
- No user clip planes (`gl_ClipDistance`), and no bitwise operations in shaders, so no shader palette/CLUT decoding
  that needs them.
- Limits [M]: `GL_MAX_TEXTURE_SIZE` 4096, max viewport 4096x4096, 8 texture units, `highp` available in fragment
  shaders. Full extension list in the appendix.

### 13.2 Traps

- **GL names are huge** (70001 and up) [M SoH, parallel-n64]. Never index an array by texture or program name: SoH
  grew to 160 MB and was killed; glsm read out of bounds. Use a hash map.
- **`eglGetProcAddress` returns NULL for core GL functions.** Use `SDL_GL_GetProcAddress` [M minarch].
- **Bind a new renderbuffer before attaching it** [M minarch]. A `glGenRenderbuffers` name isn't an object until
  bound, so `glFramebufferRenderbuffer` on it is `GL_INVALID_OPERATION`, and the FBO silently has no depth (it still
  reports complete). Bind and unbind it after `glGenRenderbuffers`, or set its storage first.
- **FBO bigger than the window:** between draw passes the viewport usually reports the **window** size, so code
  that lays out from the viewport outside the pass gets the wrong size (half size in Stardew's 2x targets). Read the
  bound target's size, never the viewport, when not drawing.
- **Reading back from the GPU is slow:**
  - `glReadPixels` in the frame loop costs a whole frame, even from an old target [M AITD]; via an FBO it was a
    40 ms hitch on menu open [M minarch]. Keep capture rings on the GPU (FBO textures) and read back on demand.
  - Read back as **RGBA / UNSIGNED_BYTE**: the only format ES 2.0 guarantees. Don't count on reading a 16-bit FBO
    in its own format.
  - **Never `glCopyTexSubImage2D` the whole window every frame**: the driver reads it back on the CPU. AITD fell
    from 60.5 to 6.7 fps. For a menu background, read the shown buffer from `/dev/fb0` (pan offset) once.

### 13.3 How the swap chain works

[M kernel, 2026-12-16] The flip WSEGL asks for 3 buffers when the kernel reports more than 2
(`ui32MaxSwapChainBuffers` = fb0 size / page), else 2. Raw EGL without SDL is not paced at all (875 fps:
`OMAPLFBWaitForVSync` is a stub); SDL's vsync wait does the pacing (§7.2). Don't cut the chain to 2 for latency:
SDL's wait already stops any frame queue, and since the flip completes before the display latches it, the GPU would
draw into the buffer on screen (tearing).

---

## 14. Display FIFO underflow (picture jumps sideways)

**Symptom:** the whole picture shifts sideways for one refresh. Screenshots and GPU captures never show it (the
rendered frames are correct); only a camera pointed at the screen does. The kernel logs `fifo underflow 0x1` (owl
DE driver, `de_atm7059.c`: a sticky status checked at each flip, so memory-bus pressure somewhere in the previous
frame) [M AITD].

**Counting it:** `dmesg | grep -c 'fifo underflow'` around a fixed test, and always log the frame rate next to it:
a slow build shows fewer underflows because it flips less.

**Mechanism** [M kernel investigation, 2026-11]: heavy CPU write streams (write-combined uploads, or big cached
fills) saturate the DDR through the CPU's own port; the GPU's writes back up on the shared NoC path, and the
display's reads wait behind them. The L2 (PL310) **double linefill** is the main amplifier.

**Fixes, best first:**
1. **Remove big per-frame CPU writes.** AITD's real trigger was upstream zeroing a ~900 KB table for every 3D model
   drawn (several MB of writes a frame, 45% CPU) [M AITD, 2026-12-02]. Every other lever only lowered the rate.
2. **Draw into the window, not a full-screen FBO** (§7.5). AITD's 640x400 RGB565 + D24S8 scene target drawn to the
   window: 12-18 per 100 s; the scene drawn straight into the window (EGL depth 24 + stencil 8, viewport below
   the bar): 0. sm64coopdx,
   OpenTyrian and Sonic Mania (which uploads a 1024x512 video frame every frame) draw into the window and log 0.
3. **Upload only dirty rectangles, only on change.** A full 320x200 texture uploaded and drawn every frame added to
   it (upload alone or draw alone did not).
4. **Run fb0 at 16 bpp** (§7.4): 18 → 1 in 3 runs [M AITD2].
5. Test only: `echo nodlf > /sys/module/cpu_owl/parameters/l2_prefetch` gives 0 underflows but about +7% CPU in
   emulators, so the default stays on.

Not the cause: window pixel format, SD streaming, IRQs on CPU 0, scene content. Tested with no effect: the DE
critical thresholds, DMM/NoC priorities, SGX BIF bits, GPU power settings. Full write-up:
`docs/RG35XX_DE_FIFO_UNDERFLOW.md` at the repo root.

---

## 15. Hangs, crashes and kernel hazards

### 15.1 CPU speed and heat

- CPU steps: 240/504/720/840/1008/1104/1200/1296/1392/1488 MHz (kernel patch 0010; the public rg35xx-cfw source
  capped them at 900 MHz). Ports use **1.2 GHz** (`overclock.elf $CPU_SPEED_GAME`).
- **1.488 GHz (`CPU_SPEED_PERF`) hard-locked the SoC** within seconds with the GPU busy at 60 fps (4 out of 4 runs)
  [M Isaac, stock kernel]. A hard lock can corrupt the SD card. Don't use it.
- **Thermal** trips at 80/86/92 °C; at 80 °C the CPU is **clipped to 504 MHz**. A long benchmark that suddenly
  halves its speed is probably throttling.

### 15.2 GPU hangs

- Killing a GL client with SIGKILL while gdb has it stopped **wedged the SGX** (PVR_K sync dump; the next GL init
  hangs; only a reboot recovers it).
- Attaching gdb (`catch syscall`) to minarch running PPSSPP **hung the whole console** (no ADB, no ping; hard
  reboot) [M PPSSPP]. `strace -c` on one thread was safe.
- Avoid running GL clients under gdb. Profile with the sampler of §16 instead.
- After any black or frozen output: check `dmesg` (panic, PVR dump), then run a known-good canary (gambatte) before
  blaming your code.

### 15.3 Kernel hazards

- **Reading `/proc/stat` at about 1 kHz oopsed the kernel.** Sample `/proc` at 2-10 Hz in test harnesses.
- **The kernel log:** a live `cat /proc/kmsg` reader next to a game wedged the vsync ioctl forever
  [M OpenTyrian]; read `/dev/kmsg` with care. On the stock kernel every page flip printed `set_par` (98% of the
  log); it is gone in the source-built kernel (patch 0003) and NOP-patched in older MiaUI uImages.

---

## 16. Measurement toolkit

- **Clock first:** a parked MinUI leaves the CPU at 504 MHz. Pin it (`overclock.elf 1296000`) before benchmarking.
- **GPU time:**
  - `glFinish()` before and after a pass, or before the swap: the CPU waiting time is the GPU backlog.
  - Compare uncapped (vsync off) frame rates to tell GPU from CPU limits; vsync hides both behind 60 or 30.
- **Frame timers per phase:** update, draw submit, `End`/flush, upload, swap. Log the worst frame per window too;
  averages hide hitches.
- **CPU profile:** a SIGPROF sampler logging PC and LR (an LD_PRELOAD shim) beat guessing every time. Resolve with
  `addr2line` on the unstripped `-g` twin (`-g` doesn't change the code).
  - The kernel runs at HZ=100 [M MorpheusCast]: a 1 ms `ITIMER_PROF` fires every 10 ms of CPU time, so write each
    sample at once rather than buffering. Samples per second / 100 = cores in use: a GL thread far below 1.0 is
    waiting on the GPU.
  - Don't use `alarm()`/SIGALRM in the shim (it broke an emulator), and match the program name: the shell that
    starts it inherits LD_PRELOAD too.
- **Screenshots:** an in-app `glReadPixels` hook (`UISHOT=` style) for exact frames. `/dev/fb0` shows only one in 3
  swaps (3 buffers): for a static screen swap 3 times first, and check the depth (`fbdepth`). One page is 640x480
  BGRA (1,228,800 bytes) at 32 bpp, or RGB565 (614,400 bytes) at 16 bpp.
- **Input injection:** write `input_event` structs to `/dev/input/event1` with the codes of §4.2. Check
  `pidof minui.elf` first, so the presses don't go to MinUI.
- **Memory:** see §6.2.

---

## Appendix: GL extensions

Reported by the driver [M]:
- `OES_rgb8_rgba8`, `OES_depth24`, `OES_packed_depth_stencil`, `OES_depth_texture`, `OES_texture_npot`
- `OES_vertex_half_float`, `OES_texture_float`, `OES_texture_half_float`, `OES_element_index_uint`
- `OES_mapbuffer`, `OES_fragment_precision_high`, `OES_standard_derivatives`, `OES_vertex_array_object`
- `OES_compressed_ETC1_RGB8_texture`, `OES_EGL_image`, `OES_required_internalformat`, `OES_get_program_binary`
- `OES_egl_sync`, `OES_surfaceless_context`
- `EXT_discard_framebuffer`, `EXT_blend_minmax`, BGRA8888
