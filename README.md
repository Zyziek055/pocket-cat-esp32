# Pocket Cat for ESP32-S3

A three-button virtual pet for the Seeed Studio XIAO ESP32S3 and a 240 × 240 ST7789 display.
Feed the cat, clean up after it and play a quick game as it grows from kitten to adult.

<p align="center">
  <img src="assets/pet.png" width="43%" alt="A ten-day-old kitten on the physical display">
  <img src="assets/draw.png" width="43%" alt="A Lottery card showing a custom dog photo">
</p>

The finished build uses a [3D-printed case](#3d-printed-case) and a hand-wired perfboard.
The dog photo above is a custom card.

![The pet screen, Mouse hunt and Cat echo](assets/overview.png)

| ![Lottery card turning over to reveal a pixel art pet](assets/lottery.gif) | **Lottery** gives you one draw per pet day. Each card appears once before the deck repeats. The sketch includes two illustrated cards. You can replace them with your own photos. |
| --- | --- |

*The three pixel-art screens and animated card are simulated captures from the firmware renderer.*

## What you can do

- Track food, mood, energy and age. The cat keeps its routine during deep sleep.
- Catch falling treats, spot mice in three holes or repeat a sequence of paw prints.
- Browse a shuffled gallery or start a slideshow.
- Add a short video with sound to **Play → Visit a friend**.

## Hardware and wiring

Use an 8 MB XIAO ESP32S3, an SPI ST7789 module with a backlight control input,
three momentary buttons and a passive piezo disc with a 220 Ω series resistor.
The table uses the **D labels on the board**. Connect each button to ground.
The firmware enables internal pull-ups.

| Connection | XIAO pin |
| --- | --- |
| Display CS / DC / RST | D0 / D1 / D2 |
| Display SCK / MOSI | D8 / D10 |
| Backlight control | D7 |
| Up / Down / Action | D4 / D5 / D6 |
| Piezo through 220 Ω | D3 |
| 3.3 V display supply / common ground | 3V3 / GND |

The display is mounted upside down. Adjust `DISPLAY_ROTATION` in
[HardwareConfig.h](Tamagotchi/HardwareConfig.h) if yours faces the other way.

## 3D-printed case

The photographed build uses the **+1.5 mm rear shell**. The body measures
54 × 74 × 27 mm and stands 84.5 mm tall including the ears.

| Printable part | Copies | Orientation |
| --- | ---: | --- |
| [Front shell](enclosure/stl/front_shell.stl) | 1 | Outer face down |
| [Rear shell](enclosure/stl/rear_shell.stl) | 1 | Outer face down |
| [Button cap](enclosure/stl/button_cap_print_3.stl) | 3 | Button head down |
| [Button keeper](enclosure/stl/button_keeper.stl) | 1 | Flat |

Print at 100% in millimetres. Suggested starting settings are PETG, a 0.4 mm
nozzle and 0.2 mm layers. Check the front board ledges for support in your slicer.
To adapt the fit, open [enclosure.scad](enclosure/source/enclosure.scad) in
OpenSCAD with [inputs.scad](enclosure/source/inputs.scad) beside it.

### Inside the case

<p align="center">
  <img src="assets/perfboard.png" width="420" alt="Hand-soldered wires on the back of the perfboard inside the open case">
</p>

The photo shows the solder side of the board. Several connections use the same wire colour.

The build uses a **40 × 60 mm perfboard** with 2.54 mm pitch.
Use the pin table above to trace connections.

1. Fit the three caps from inside the front shell and install the keeper.
   Check that each cap moves freely.
2. Secure the display separately. The case has no integrated LCD clips.
   Mount the XIAO on the display side of the perfboard with USB-C pointing
   left when viewed from the front. Seat the board on its four supports.
3. Secure the battery and piezo in the rear pockets. The model allows
   30 × 40 × 5 mm for the cell and 4.5 mm between the cell and board.
   Insulate exposed joints and check for pressure on the cell before closing.
4. Route wires clear of the seam. The design has ten M2 screw positions
   (two keeper, four board, four case). Check screw lengths against your print.

## Build and install

1. Install **esp32 by Espressif Systems** in Arduino IDE's Boards Manager.
   This build was tested with core **3.3.12**.
2. Install **Adafruit GFX Library** (1.13.0), **Adafruit ST7735 and ST7789 Library**
   (1.12.0) and **Adafruit BusIO** (1.17.4) through Library Manager.
3. Open [Tamagotchi.ino](Tamagotchi/Tamagotchi.ino), select **XIAO_ESP32S3**
   and the board's USB port. Enable **USB CDC On Boot** to keep D6 and D7 free.
4. Leave **Erase All Flash Before Sketch Upload** disabled to retain saves and
   video. Click **Upload**. The sketch includes its own [partition table](Tamagotchi/partitions.csv).

With the same core and libraries installed, compile from the repository root with:

```sh
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 Tamagotchi
```

## Controls

Tap **Action** to open the care menu or confirm a choice. Use **Up** and **Down**
to move through menus. Hold **Action** for 800 ms to choose Pet, Photos or Lottery.
Holding it during a video ends the visit early and returns to the game list.

| Screen | Controls |
| --- | --- |
| Catch treats | Up moves left, Down moves right. Hold to keep moving. |
| Mouse hunt / Cat echo | Up, Down and Action select left, middle and right. |
| Photos | Up and Down browse. Action toggles the slideshow. |
| Lottery | Action draws a card or shows the time until the next draw. |

After 60 seconds of inactivity the device sleeps. Press **Up** to wake it.
Holding **Up and Down** while resetting the board starts a new pet and clears its progress.

## Personal photos

Install Python 3 and Pillow (9.1 or later). Put up to 256 gallery images in
`photos/` and lottery images in `photos/lottery/`. Use JPEG, PNG, BMP or WebP.
The gallery is empty on a fresh checkout.

```sh
python3 tools/convert_photos.py
```

Rebuild and upload the sketch. The generated `Tamagotchi/PhotosLocal.h` replaces
both sample cards, even when you supply only gallery images. Move that header
outside the sketch and rebuild to restore the samples. If the sketch exceeds
the app partition, use fewer images or lower `--quality`.

## Optional video

Install FFmpeg (including ffprobe), Pillow and esptool 5. Upload the sketch with
the included partition table first. Put a short clip in `video/` and close the
serial monitor before writing the media partition.

```sh
python3 tools/convert_video.py video/clip.mp4
esptool --chip esp32s3 write-flash 0x340000 build/media.bin
```

The converter crops the centre square and encodes 240 × 240 frames at 20 fps.
Try `--fps 15` or `--quality 65` if the clip exceeds the partition.
Keep source media, generated headers and compiled binaries private.

## Tests

On Linux, install Bash, a C++17 compiler, libturbojpeg development headers,
Python 3, Pillow and FFmpeg with libx264. Run the host suite from the project root.

```sh
bash tests/run_all.sh
```

## Credits and license

Based on [derdacavga/Esp32-Tamagotchi](https://github.com/derdacavga/Esp32-Tamagotchi).
The sprites in `Sprites.cpp` and `Sprites.h`, the pet simulation, character
animation and sketch derive from that project. This adaptation changes the
display, input, sound and save handling and adds games and media support.
The two sample card illustrations were created for this edition.

Released under the [GNU General Public License v3.0](LICENSE).
