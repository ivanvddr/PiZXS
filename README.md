# PiZXS

PiZXS is a ZX Spectrum 48K emulator developed for the Raspberry Pi Pico (RP2040) using the Arduino IDE environment.
The project integrates support for the ILI9341 SPI display, .z80 snapshot loading from SD card (or LittleFS), PS/2 keyboard input, Kempston joystick, and PWM audio output.
It is the sibling project of **PiMSX** (MSX1 emulator on the same hardware): https://github.com/ivanvddr/PiMSX

# 🚀 Features
  -  Core: Emulation of the Z80 CPU @ 3.5 MHz, full 48K memory map and 50Hz PAL timing (69888 T-states per frame).
  -  Video: ULA emulation with **scanline-accurate rendering** — every raster line is decoded at the exact moment the real ULA would have read the RAM.
  -  Display: ILI9341 320×240 SPI (TFT_eSPI + DMA), with the 256×192 ZX screen centered over a real-color border.
  -  Storage: Loading .z80 snapshots (v1/v2/v3, with RLE compression) and .jpg cover previews from MicroSD or LittleFS.
  -  Audio: PWM beeper generation at 22050 Hz (8-bit) driven by DMA, with a two-stage analog low-pass filter.
  -  Input: Kempston joystick (via GPIO) and PS/2 keyboard mapped to the original 8×5 ZX key matrix.
  -  Menu: "PiZXS" main menu with START BASIC / LOAD GAME and a file browser with cover art.

# 🛠️ Hardware Requirements
To build the project, you will need the following components:

 - Microcontroller: Raspberry Pi Pico (RP2040).
       <!-- image slot: upload your photo (drag & drop into the GitHub editor, or an images/ folder) then uncomment and paste the URL
       <br/><img width="300" height="300" alt="pico" src="https://github.com/user-attachments/assets/XXXX" /> -->

 - Display: 2.8" ILI9341 SPI (320×240) with integrated SD reader.
       <!-- image slot
       <br/><img width="640" height="200" alt="tft-display-2 8-spi" src="https://github.com/user-attachments/assets/XXXX" /> -->

 - Audio:
    - Two-stage low-pass filter (connected to a PWM GPIO).
    - PAM8403 amplifier (configured in mono mode).
          <!-- image slot
          <br/><img width="300" height="225" alt="pam8403-1" src="https://github.com/user-attachments/assets/XXXX" /> -->

    - 3W / 4–8Ω speaker
          <!-- image slot
          <br/><img width="300" height="300" alt="speaker" src="https://github.com/user-attachments/assets/XXXX" /> -->

 - Input:
    - PS/2 connector for a PC keyboard to use in Basic mode.
          <!-- image slot
          <br/><img width="200" height="204" alt="ps2-connector" src="https://github.com/user-attachments/assets/XXXX" /> -->

    - 1× directional joystick board with 5-way switch + fire button (Kempston).
          <!-- image slot
          <br/><img width="300" height="161" alt="COM-5WS-01" src="https://github.com/user-attachments/assets/XXXX" /> -->

# 🔌 Wiring
The Raspberry Pi Pico is the core of the system. Below are the detailed connections, divided by module.

## 1. ILI9341 Display & SD Card

The display and the SD card run on two separate SPI buses to ensure maximum loading speed and video refresh rate.

Display pins (SCK / MOSI / MISO / DC / RESET / CS) are defined in the `User_Setup.h` of the TFT_eSPI library, not in the sketch — a working ILI9341 + Pico configuration is documented in the PiMSX project.
The SD card pins are instead defined in `ZXLoader.h`:

| Component | Module Pin | Pico Pin (GPIO) | Note |
|----------|-------------|------------------|------|
| SD Card  | SD_CS       | GP13             | |
|          | SD_SCK      | GP10             | |
|          | SD_MOSI     | GP11             | |
|          | SD_MISO     | GP12             | |

## 2. Audio (PWM + Filter + Amplifier)

Audio is generated via PWM on pin GP15.<br/>
The PWM slice is clocked exactly at the sample rate (22050 Hz, 8-bit resolution), so the signal passes through a passive two-stage low-pass filter (same design as PiMSX) that removes the carrier before entering the PAM8403 amplifier.<br/>
**Audio Filter Schematic**<br/>

                       R1 = 3.3 kΩ          R2 = 1 kΩ
          IN_PWM ----[ R1 ]----o----[ R2 ]----o----> IN PAM8403
                        V1     |      Vout    |
                             [ C1 ]         [ C2 ]
                             15 nF          47 nF
                               |              |
                              GND            GND

      Note: This cascade configuration is effective for converting a PWM signal into a clean analog voltage for the input of the PAM8403 amplifier, while attenuating the high frequencies of the PWM carrier.

PAM8403 must be powered from an external 5V supply with a common GND shared with the Pico.

## 3. PS/2 Keyboard & System Buttons

The PS/2 keyboard is powered at 3.3V directly from the Pico.
Both lines use internal pull-ups; the CLOCK line is interrupt-driven (falling edge).

| Device   | Function   | Pico Pin (GPIO) | Note |
|----------|------------|------------------|-----|
| Keyboard | PS2 DATA   | GP27 ||
|          | PS2 CLOCK  | GP28 ||
| Reset    | RESET/MENU | GP26 |reserved pin, optional button (`PIN_RESET_BUTTON`)|

## 4. Joystick (Kempston)

The joystick uses internal pull-up resistors.
Each direction/fire contact closes to GND.

| Function | Pico Pin (GPIO) |
|----------|-----------------|
| UP       | GP2 |
| DOWN     | GP3 |
| LEFT     | GP4 |
| RIGHT    | GP5 |
| FIRE     | GP6 |

Kempston format (read at Z80 port 0x1F): bit0=RIGHT, bit1=LEFT, bit2=DOWN, bit3=UP, bit4=FIRE.

# 📝 Technical Notes

- Power:<br/>
    Pico powered via USB.<br/>
    Display uses VSYS (5V required for SD reader).<br/>
    PS/2 keyboard must support 3.3V, otherwise use voltage dividers.<br/>
    Audio amplifier requires dedicated 5V to avoid noise.<br/>

- Dual-core split:<br/>
    Core 0: input polling (keyboard + joystick), Z80 frame execution, scanline decoding, beeper sampling.<br/>
    Core 1: 4bpp→RGB565 expansion via LUT and DMA push to the display; audio is fully automatic (DMA + IRQ on this core).<br/>

- Audio:<br/>
    A DMA channel driven by the PWM wrap DREQ feeds one sample per period into the CC register — the CPU never pushes samples one by one.<br/>
    Double buffer of 441 samples per frame (22050 Hz / 50 Hz): while the DMA plays buffer N, core 0 is already generating buffer N+1; the end-of-buffer IRQ on core 1 re-arms the next buffer.<br/>

- Video timing (scanline-accurate):<br/>
    Each of the 192 lines is decoded at T = 14336 + line × 224, exactly when the real ULA scans it (INT at T=0, active video T=14336..57343, VBlank until 69888).<br/>
    This eliminates spurious cursors in BASIC listings and tearing artifacts during scrolling, at a cost of ~0.3 ms per frame (~1.5% of the 20 ms budget).<br/>

- Frame skip:<br/>
    `ZX_FRAMESKIP` in `ZXConfig.h`: 0 = video refreshed every frame (50 fps). With N > 0 the display update runs only every (N+1) frames, while CPU and audio still execute every frame — emulation speed and beeper pitch are untouched, only smoothness is traded for CPU time.<br/>

- TFT_eSPI Configuration:<br/>
    Replace User_Setup.h with:<br/>
        - Driver: ILI9341<br/>
        - SPI Frequency: 80MHz<br/>
        - DMA: Enabled<br/>

If you notice graphical glitches, reduce SPI frequency to 60MHz.

# 📂 Software Setup

The project is developed for Arduino IDE using the RP2040 core by Earle Philhower (multicore, LittleFS, `hardware/pwm.h`, `hardware/dma.h`).<br/>

## Required Libraries

Make sure you have installed:<br/>
    - TFT_eSPI (configured for ILI9341 on Pico, DMA enabled)<br/>
    - TJpg_Decoder (for game cover previews)<br/>
    - SD and LittleFS<br/>

## ZX Spectrum 48K ROM

The emulator boots from the original 48K ROM (BIOS + BASIC), which must be supplied by the user:<br/>
    1. Place the 16KB ROM image (exactly 16384 bytes) named **rom48.rom** inside the sketch **data/** folder.<br/>
    2. Upload it to the Pico flash with the LittleFS Upload Tool.<br/>

**NB**: The project does not include the original ZX Spectrum ROM. Good news: Amstrad, the current owner of the Sinclair ZX Spectrum, has publicly authorized the free distribution of the original ROM images **for emulation purposes**, as long as the copyright messages are not altered (statement collected on World of Spectrum, worldofspectrum.org).

## SD Card Structure

The emulator looks for games inside the /PiZXS directory.<br/>
The SD card is checked first; if no card is detected, the emulator automatically falls back to LittleFS.<br/>
Organize your SD card like this:<br/>

```text
PiZXS/
├─ games/
│   ├─ manic.z80
│   ├─ manic.jpg
│   ├─ jetpac.z80
│   ├─ jetpac.jpg
│   └─ noImage.jpg
```

Images must be 200x150px jpg, no progressive format.<br/>
Cover art is optional: when a .jpg is missing, the browser falls back to noImage.jpg.

## Using LittleFS Instead of a Physical SD Card

Instead of using a physical SD card, you can store rom48.rom and the entire PiZXS folder directly inside the Pico's onboard flash memory.<br/>
To do this, use the LittleFS Upload Tool for Arduino IDE, which uploads the contents of your local /data folder into the Pico's flash filesystem.<br/>
Official documentation:<br/>
Arduino-Pico LittleFS guide:<br/>
https://arduino-pico.readthedocs.io/en/latest/filesystems.html<br/>
LittleFS Upload Tool (arduino-littlefs-upload):<br/>
https://github.com/earlephilhower/arduino-littlefs-upload<br/>

# 🧩 Project Structure

| File | Role |
|------|------|
| PiZXS.ino | Entry point: clock/voltage setup, application states (MENU / BASIC / GAME), dual-core bootstrap and frame pacing |
| Z80.cpp / Z80.h | Z80 CPU core shared with PiMSX, patched with a 16-bit I/O port callback |
| Spectrum.cpp / Spectrum.h | The 48K machine: memory map, I/O ports (keyboard matrix, Kempston), event-driven beeper, frame loop with ULA-accurate scanline timing |
| ZXDisplay.cpp / ZXDisplay.h | ULA video: 4bpp double framebuffer, scanline decoder, LUT palette expansion, DMA strip push to the ILI9341 |
| ZXAudio.cpp / ZXAudio.h | Beeper output: PWM @ 22050 Hz + DMA with double-buffer IRQ switching |
| ZXKeyboard.cpp / ZXKeyboard.h | PS/2 "Set 2" decoder (clock-edge interrupt) mapped to the ZX 8×5 key matrix (Shift/Ctrl, extended keys) |
| ZXJoystick.cpp / ZXJoystick.h | Kempston joystick reader (GPIO pull-ups + debounce) |
| ZXLoader.cpp / ZXLoader.h | Unified media loader: .z80 snapshot parser (v1/v2/v3, RLE) and .tap tape engine (LD-BYTES trap + LOAD "" autotype) |
| ZXMenu.cpp / ZXMenu.h | Main menu with logo (START BASIC / LOAD GAME) |
| ZXGameBrowser.cpp / ZXGameBrowser.h | File browser: alphabetical .z80 list (up to 200 entries) with .jpg covers via TJpg_Decoder |
| ZXConfig.h | Pin map and emulation parameters (Z80 clock, frame timing, audio rate, frame skip, system clock) |
| PiZXSLogo.h | Menu/browser logos (RGB565 bitmaps) |
| data/ | LittleFS image source: place rom48.rom here, plus the /PiZXS/games folder with your snapshots and covers |

# 🎮 Usage

1. **Startup**: On boot, the main menu "PiZXS" appears.<br/>
2. **Navigation**: Use the joystick to move between options:<br/>
    **START BASIC**: Boots the Spectrum 48K ROM into a clean BASIC session: type on the PS/2 keyboard (mapped to the original 8×5 matrix) as on a real Spectrum.<br/>
    **LOAD GAME**: Opens the file browser to load a .z80 from SD/LittleFS.<br/>
3. **Game Browser**: Scroll through the alphabetical game list with the joystick; the cover art of the selected game is shown on screen. Press FIRE to load the selected .z80: the snapshot (CPU registers + RAM) is applied instantly and the saved border color is restored.<br/>

NB: The loader also implements tape loading for **.tap** files: the machine is reset to a clean BASIC, LOAD "" + ENTER is typed automatically, and the ROM LD-BYTES routine ($0556) is trapped so each block is served instantly from the file instead of emulating the real audio pulses. This feature is currently **disabled and untested** in the game browser (only .z80 files are listed): to experiment, change the browser extension to ".tap" (`setFileExt` in PiZXS.ino) and re-enable the per-frame tape update (`zxLoader.aggiornaNastro(...)` in `ZXloopGames()`).

# ⚡ Performance & Overclock

To achieve acceptable emulation speed, the Raspberry Pi Pico is pushed beyond its factory specifications.<br/>
In ino file setup:<br/>

```cpp
// --- Overclock (PICO_CLOCK_KHZ in ZXConfig.h) ---
vreg_set_voltage(VREG_VOLTAGE_1_20);            // core voltage raised to 1.20V
set_sys_clock_khz(PICO_CLOCK_KHZ, true);        // 252 MHz
clock_configure(
  clk_peri,
  0,                                            // no glitchless mux
  CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS,
  PICO_CLOCK_KHZ * 1000,
  PICO_CLOCK_KHZ * 1000
);
```

`ZXConfig.h` sets `PICO_CLOCK_KHZ` to 252 MHz. Based on the experience documented for PiMSX, higher clocks such as 276 MHz are generally achievable without special precautions, so adjust `PICO_CLOCK_KHZ` if you need more headroom.<br/>
This frequency allows:<br/>
    - SPI bus at 80MHz for the display<br/>
    - Real-time processing of the Z80 (3.5 MHz), 50Hz video with scanline decoding and 22050 Hz audio<br/>
You may still notice slowdowns in some games, graphical glitches, or audio ticks due to timing desynchronization.

# ⚠️ Disclaimer

This project is provided "as is", for hobby and experimental use.<br/>
Overclock: May reduce microcontroller lifespan or cause thermal instability.<br/>
Hardware: The author is not responsible for damage to components (Pico, display, speaker), overheating, or malfunctions caused by incorrect wiring or use of the provided software.<br/>
Games: Game snapshots and ROM images are copyrighted by their respective owners and must be used in compliance with applicable laws.<br/>
Risks: Any hardware or software modification is performed at the user's own risk.

# 📜 License & Credits

**Author**: Ivan Vettori *ivanvddr*<br/>
**License**: GNU GPL v3.0<br/>
**Credits**: This project shares its Z80 core and hardware architecture with PiMSX (MSX1 emulator for the Pico): https://github.com/ivanvddr/PiMSX<br/>
Thanks to the Arduino-Pico core (Earle Philhower) and to the TFT_eSPI / TJpg_Decoder libraries (Bodmer).

