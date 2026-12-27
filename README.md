<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-ecat

Soviet and Eastern-bloc home and office computers on a single RP2350. It runs
on the [FRANK](https://rh1.tech/projects/frank) boards, the
[Murmulator](https://murmulator.ru) 1 and 2 and others with an RP2350 and
8 MB of PSRAM, with HDMI or VGA, a USB or PS/2 keyboard, gamepads, and disk and
tape images on a microSD card.

| | |
|---|---|
| ![Welcome screen](screenshots/welcome.png) | ![File browser (F11)](screenshots/files.png) |
| ![The menu (F12)](screenshots/menu.png) | ![Settings](screenshots/settings.png) |
| ![БК0010-01 with ANDOS](screenshots/bk.png) | ![Агат-9](screenshots/agat.png) |

The emulation is [eCat3](https://github.com/Ptr314/ecat3) by Mikhail Revzin, a
universal emulator of the computers of the USSR and its neighbours, compiled
for the microcontroller. The machines are grouped into families; each family is
one firmware, with its configurations and ROMs built into flash.

- 1024x768 on HDMI (800x600 on VGA), each machine's picture at the largest whole
  scale that fits, 50 frames a second as the machines have; 640x480 at 60 on M1
  and Z0, whose HDMI is made by the PIO
- sound from the board's DAC or PWM, or in the HDMI cable
- tape recorders and floppy drives: images load from the card through a file
  browser that shows what is in them
- both cores of the RP2350 where one is not enough (ДВК, УК-НЦ, МС 0585, Поиск)
- a welcome screen with the machine turning on its drawing sheet, and menus
  over the paused machine, in 640x480
- a CRT look: scanlines, and an aperture grille (not on M1 and Z0 HDMI; scanlines
  only on VGA). It takes time from the machines that need both cores: УК-НЦ runs
  at 5.9 MHz with the scanlines and 4.3 with the grille

## Machines

| Firmware | Machines |
|---|---|
| `rk86` | Радио-86РК, Спектр-001, Микроша, Апогей БК-01Ц |
| `agat` | Агат-7 (140 KB and 840 KB drives, -pp, -max), Агат-9 (-pp, ЯЗС) |
| `bk` | БК0010, БК0010-01, БК0011М: plain, with the КНГМД, А16М or СМК-512; БК0011М МСТД |
| `dvk` | ДВК-1, ДВК-2 (ИЕ15), ДВК-3 (КСМ, КГД), ДВК-4 (КЦГД) |
| `uknc` | УК-НЦ, УК-НЦ (031), УК-НЦ (Бейсик) |
| `e85` | Электроника МС 0585, with МС 1702, with the hard disk |
| `poisk` | Поиск-1, 128 KB, with the cartridge RAM, with the КНГМД 302 |
| `orion` | Орион-128 (М1, М3 with disks, Z80 Card II) |
| `irisha` | Ириша (ГМД-70, КНГМД), Диалог, Каспий |
| `unior` | Юниор ФВ-6506, Арго ФВ-6511 |
| `pravetz` | Правец-82, -8М, -8А, -8А (full), -8С (Apple II), Правец-8Д (Oric) |

Most machines run at full speed. These come close: Поиск-1 at 90-100% (of its
5 MHz), ДВК-4 at about 85% (4.6 of 5.5 MHz), and МС 0585 at 85-95% while it
starts (of 6.67 MHz; about 70% with the МС 1702). On M1 and Z0 HDMI, where the
processor makes more of the picture, УК-НЦ runs at 75-80% of its 8 MHz and
МС 0585 at 75-90% (about 60% with the МС 1702). МС 0585 tests itself for over a
minute before it shows anything.

## Hardware

| Board | Outputs | |
|---|---|---|
| M2 | HDMI, VGA | FRANK M2, MegaFRANK, miniFRANK, Murmulator 2.0 |
| PB | HDMI, VGA | FRANK PGA |
| M1 | HDMI, VGA | Murmulator 1.x with a Pico 2 |
| NA, NB | HDMI | FRANK Next, revisions A and B |
| FZ | HDMI | FRANK Z0 |
| FN | HDMI | FRANK Nano |
| Z0 | HDMI | Waveshare RP2350-PiZero |
| OP | HDMI, VGA | Olimex PICO-PC with a Pico 2 |
| OL | HDMI | Olimex RP2350pc |
| AF | HDMI | Adafruit Fruit Jam |

Each needs an RP2350 with 8 MB of PSRAM. The board's pins and drivers are
[frank-sdk](https://github.com/rh1tech/frank-sdk)'s.

## Installing

1. Take the release's ZIP for your board and output, for example
   `frank_ecat_m2_hdmi_2_00.zip`, and from it the family you want (each
   UF2 is there on its own too: `m2_frank-ecat-bk_hdmi_2_00.uf2`). Hold
   BOOTSEL, plug the board in, and copy the UF2 to the RP2350 drive (or
   `picotool load -x FILE.uf2`).
2. Unpack `frank-ecat-sdcard_2_00.zip` onto a FAT32 microSD card. It has
   an empty folder per machine type, for your own disk and tape images:

   ```
   /ecat/software/bk/
   /ecat/software/agat/
   /ecat/software/radio-86rk/
   ...
   ```

   No software is included. Without a card the machines still start, with
   empty drives; the Правец ones need their ROMs on it.

   The machines' ROMs are in the firmware, but for these: they are Apple's and
   the Oric's, whole or in large part, so you supply them. A Правец without its
   ROM shows the name of the file it misses; an Агат starts without its own, and
   only its 140 KB drive cannot boot.

   | File | For | Size | CRC32 |
   |---|---|---|---|
   | `/ecat/computers/pravetz/files/fdc140-p5.bin` | the 140 KB drives of the 82, 8М, 8А and 8С | 256 bytes | `ce7144f6` |
   | `/ecat/computers/pravetz/files/pravetz-82-rom.bin` | Правец-82 | 12 KB | `85da8337` |
   | `/ecat/computers/pravetz/files/pravetz-8a-rom.bin` | Правец-8А, -8С | 16 KB | `8cbece0b` |
   | `/ecat/computers/pravetz/files/pravetz-8d-rom.bin` | Правец-8Д | 16 KB | `58079502` |
   | `/ecat/computers/pravetz/files/pravetz-8m-rom.bin` | Правец-8М | 12 KB | `caf613ef` |
   | `/ecat/computers/agat/files/flop140.boot.bin` | Агат-7: the 140 KB drive | 256 bytes | `c6e4850c` |
   | `/ecat/computers/agat/files/flop140.boot.v2.bin` | Агат-9: the 140 KB drive | 256 bytes | `964a0ce2` |
3. Plug in a keyboard and a display, and power the board.

To change family, flash another firmware; the card stays the same.

## Using it

At power-on the model used last turns on its drawing sheet for a few seconds;
any key starts it at once.
Another model of the family is chosen in the settings (Machine) and starts
at once.

- **F11**: the files, opening in the machine's software folder. Enter loads:
  a program into memory, a tape image into the tape recorder, a disk image into
  its drive. Ins has more: which drive, load and restart, take out.
- **F12** (Select + Start or Home on a gamepad): the menu: resume, files, restart,
  settings.
- **DEL** held while the board starts: every setting back to its default, saved.
  The picture is then plain DVI, for a monitor that shows nothing of the HDMI
  one, and the sound is on the board.

The picture is plain DVI and the sound on the board's own output until HDMI is
chosen for the sound (a board with no other output starts with HDMI).

The settings are the model, what is in the drives and the tape recorder with its
Play, Stop and Rewind, the CRT look, the sound's output and volume, the CPU, PSRAM
and flash clocks, and the welcome screen. They are saved to `/ecat/frank.ini` on
leaving. By default the CPU runs at 504 MHz and the memories at the most the board
takes. New clocks restart the board; the PSRAM is tested at them, and after a
start that fails the defaults come back.

A gamepad is the cursor keys, Space and Enter. The machine stands still while a
menu is open.

## Building

You need the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.2
(`PICO_SDK_PATH`, default `~/pico/pico-sdk`), the Arm GNU toolchain, CMake,
Ninja and Python 3.

The `.ext` machines are flattened at build time by eCat3's own console build,
so build that on the host first:

    cmake -S ecat3/src -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_GUI=OFF -DENABLE_HEADLESS=ON
    cmake --build build-host

Then the firmware:

    git submodule update --init
    ./build.sh                               # every family for M2, HDMI
    ./build.sh --board PB --video vga bk     # one family
    ./release.sh                             # every board: the ZIPs, and the card's

HDMI comes from the RP2350's HSTX; M1 and Z0, whose pins it does not reach, use
the PIO driver. `--driver pio` builds that one for any other board too.

`./build.sh --help` lists the boards and options. The debug console is on the
UART of NA, NB and OL, and of any board with `--console uart`; `--console usb`
puts it on the USB port, for development: no USB keyboard, but
`./flash.sh FILE.uf2` reflashes the board without touching it.

Console commands: a typed line goes to the machine's keyboard; `~C m~` opens the
menu and `~C files~` the files, `~C m N~` restarts as model N, `~C k down ret~`
sends keys (cursor, `esc`, `tab`, `bs`, `f1`..), `~C del~` in the first seconds is
DEL held at power-on, `~C s~` prints the status,
`~C prof~` a sampling profile (`tools/prof.py`), `~C help~` the rest, `~BOOT~`
reboots into BOOTSEL and `~RST~` reboots. A watchdog watches the firmware: after
a hang it prints where it stopped and enters BOOTSEL by itself.

`tools/host_render.sh` draws the menus and the welcome screen on the desktop.

eCat3 is vendored in `ecat3/`, with every change guarded by `ECAT_EMBEDDED` and
listed in `ecat3/PATCHES.md`; `tools/host_check.sh` runs eCat3's own tests on
the patched core.

## Contributing

Install the hooks once per clone:

    tools/install-hooks.sh

They refuse commits whose message or identity credits an AI tool
(`tools/check-attribution.sh`); the same check runs on GitHub for every push
and pull request.

## Acknowledgements

The emulator
- **Mikhail Revzin**: [eCat3](https://github.com/Ptr314/ecat3), the
  emulator, its machine configurations and ROM sets, and
  [dsk_tools](https://github.com/Ptr314/dsk_tools)
- [z80-core](https://github.com/rh1tech/z80-core): the Z80 of the Орион-128 and the Арго, in
  assembly (`-DECAT_Z80=ECAT`: eCat3's own)

Libraries and drivers
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the boards, video, sound,
  storage and input; its own acknowledgements list the drivers' authors
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- **Ha Thach**: [TinyUSB](https://github.com/hathach/tinyusb)
- **ChaN**: [FatFs](http://elm-chan.org/fsw/ff/)
- **Elehobica**: the microSD SPI driver, from
  [pico_fatfs](https://github.com/elehobica/pico_fatfs)
- **Doug Lea**: dlmalloc, the PSRAM heap

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): the
  port to RP2350, the menus and the speed work

## License

frank-ecat is released under the GNU General Public License, version 3 or
later (see `LICENSE`).

- The project's own code is Copyright (c) 2026 Mikhail Matveev
  ([rh1.tech](https://rh1.tech)), GPL-3.0-or-later.
- eCat3 (`ecat3/`) is GPL-3.0, Copyright (c) Mikhail Revzin.
- The other parts keep the licences in their headers: MIT (TinyUSB code and
  the USB HID host), BSD (FatFs, the microSD driver, the Pico SDK) and public
  domain (dlmalloc).

The machines' ROMs belong to their owners and are included as eCat3 ships
them, except those that derive from Apple's and the Oric's (see *Installing*).
Software for the machines is not included.
