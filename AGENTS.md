# Working on Pocket Cat

Treat the behaviour of the physical build as the reference. Keep game balance,
animation timing and sound unchanged unless the task calls for a change.

## Verification

Run from the repository root:

```sh
bash tests/run_all.sh
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 Tamagotchi
```

- Use the core and library versions in README.md for size comparisons.
- Check a clean export too. Local builds can silently use personal photos
  and the host suite exercises build/media.bin when present.
- The integration suite copies the sketch into a temporary directory.
  Update tests/integration/run.sh when adding a compilation unit.
- Display stubs only approximate GFX. Check text, colours, frame pacing,
  wake-up and audio on hardware when available. Ask before flashing.

## Constraints

- Use board D labels. D4 is the RTC wake input. USB CDC keeps UART pins
  D6 and D7 available for Action and backlight control.
- Preserve the 240 × 240 framebuffer, rotation and SPI settings.
  Keep redraws local and avoid allocation in frame loops.
- Use unsigned elapsed-time arithmetic for millis() rollover.
- Preserve NVS keys, snapshot layout and RTC resume behaviour. Keep daily
  locks separate from pet data and coalesce writes.
- Keep partitions.csv, VideoFormat.h and tools/convert_video.py in sync.
  The media partition begins at 0x340000 on the 8 MB device.

## Generated files

- Regenerate SpriteMasks.h with python3 tools/generate_sprite_masks.py after
  changing sprites. The host suite checks it against the source artwork.
- Photos.h contains public samples. Personal conversions belong only in
  PhotosLocal.h. Never include local media or firmware binaries in commits.
- Generate public previews from an isolated checkout with only public samples.
