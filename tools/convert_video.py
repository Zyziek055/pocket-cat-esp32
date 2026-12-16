#!/usr/bin/env python3
"""Convert a video into media.bin: square baseline JPEG frames + 8-bit PCM audio for the media partition.

Layout (little-endian, see the TMV1 contract in the firmware):
  header (32 B)  magic "TMV1", version, width, height, fps, frame_count,
                 index_offset, audio_offset, audio_bytes, audio_rate
  index          frame_count x {u32 offset, u32 size}, offsets from the start of the file
  frames         baseline 4:2:0 JPEGs, each starting on a 4-byte boundary
  audio          unsigned 8-bit mono PCM (128 = silence), 4-byte aligned, after the frames
Flash with: esptool --chip esp32s3 write-flash 0x340000 build/media.bin
"""
import argparse
import array
import shutil
import struct
import subprocess
import sys
from io import BytesIO
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
FFMPEG = shutil.which('ffmpeg') or '/usr/bin/ffmpeg'

MAGIC = b'TMV1'
VERSION = 1
HEADER = struct.Struct('<4sHHHHIIIII')  # 32 bytes
INDEX_ENTRY = struct.Struct('<II')
ALIGN = 4

# The "media" partition in Tamagotchi/partitions.csv (0x340000, size 0x4B0000).
PARTITION_BYTES = 0x4B0000
DEFAULT_FPS = 20
DEFAULT_QUALITY = 80  # same as convert_photos.py: sharp on the 240x240 panel, ~15% smaller than 85
DEFAULT_SIZE = 240
DEFAULT_AUDIO_RATE = 8000

# Audio gain: the piezo is quiet, so push the level up to near full scale. Normalising to the
# absolute peak would let one click set the gain for the whole clip, so the reference is a high
# percentile instead; the rare samples above it are hard-clipped (too few to hear).
AUDIO_TARGET = 0.95
AUDIO_PEAK_PERCENTILE = 0.999
# The buzzer reproduces almost nothing below a few hundred Hz; cutting that energy out leaves
# more headroom for the frequencies it does play. 8 kHz resampling already low-passes at 4 kHz.
# The piezo (15 nF, resonant at ~4 kHz) is nearly silent below ~300 Hz.
AUDIO_HIGHPASS_HZ = 300
# Compression lifts the quiet parts towards the loud ones, so after normalising the whole clip
# sounds louder on the piezo (higher average level at the same peak). Threshold 0.05 ~ -26 dBFS,
# 6:1, fast attack so transients don't punch through, release short enough not to pump on speech.
AUDIO_COMPRESSOR = 'acompressor=threshold=0.05:ratio=6:attack=5:release=80'


def ffmpeg(*args):
    result = subprocess.run([FFMPEG, '-hide_banner', '-loglevel', 'error', '-nostdin', '-y', *args],
                            capture_output=True)
    if result.returncode:
        raise SystemExit(f'ffmpeg failed:\n{result.stderr.decode(errors="replace")}')
    return result


def has_audio(source: Path):
    probe = shutil.which('ffprobe') or '/usr/bin/ffprobe'
    result = subprocess.run([probe, '-v', 'error', '-select_streams', 'a', '-show_entries', 'stream=index',
                             '-of', 'csv=p=0', str(source)], capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f'ffprobe failed: {result.stderr}')
    return bool(result.stdout.strip())


def encode_frames(source: Path, fps: int, size: int, quality: int, max_bytes: int):
    """Stream RGB frames so long clips cannot fill the temporary directory."""
    video_filter = (f'fps={fps},crop=min(iw\\,ih):min(iw\\,ih),'
                    f'scale={size}:{size}:flags=lanczos,setsar=1')
    command = [FFMPEG, '-nostdin', '-loglevel', 'error', '-i', str(source), '-an',
               '-vf', video_filter, '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-']
    frames = []
    used = HEADER.size
    frame_bytes = size * size * 3
    with subprocess.Popen(command, stdout=subprocess.PIPE) as process:
        try:
            while raw := process.stdout.read(frame_bytes):
                if len(raw) != frame_bytes:
                    raise SystemExit('Incomplete RGB frame from ffmpeg.')
                with Image.frombytes('RGB', (size, size), raw) as image, BytesIO() as encoded:
                    image.save(encoded, format='JPEG', quality=quality, subsampling=2)
                    data = encoded.getvalue()
                used += INDEX_ENTRY.size + len(data) + (-len(data) % ALIGN)
                if used > max_bytes:
                    raise SystemExit(f'Video exceeds {max_bytes} bytes. Reduce --fps or --quality.')
                frames.append(data)
        except BaseException:
            process.kill()
            raise
        if process.wait():
            raise SystemExit('ffmpeg failed to decode video.')
    return frames


def extract_audio(source: Path, rate: int, samples: int, compress=True):
    """Mono signed 16-bit PCM from ffmpeg -> normalised unsigned 8-bit, trimmed/padded to `samples`."""
    filters = f'highpass=f={AUDIO_HIGHPASS_HZ}' + (f',{AUDIO_COMPRESSOR}' if compress else '')
    raw = ffmpeg('-i', str(source), '-vn', '-ac', '1', '-ar', str(rate), '-af', f'{filters},aresample={rate},atrim=end_sample={samples}',
                 '-f', 's16le', '-acodec', 'pcm_s16le', '-').stdout
    pcm = array.array('h', raw[:len(raw) // 2 * 2])
    if sys.byteorder == 'big':
        pcm.byteswap()
    pcm = pcm[:samples]
    levels = sorted(abs(v) for v in pcm)
    reference = levels[min(len(levels) - 1, int(len(levels) * AUDIO_PEAK_PERCENTILE))] if levels else 0
    # Gain maps s16 samples straight to the +-127 u8 range (1/256 would be unity).
    gain = AUDIO_TARGET * 127 / reference if reference else 0.0
    # Scale to 8-bit around 128 and clip symmetrically (1..255, +-127); pad short audio with
    # silence so it lasts exactly as long as the video.
    out = bytearray(min(255, max(1, 128 + round(v * gain))) for v in pcm)
    out += bytes([128]) * (samples - len(out))
    clipped = sum(1 for v in pcm if abs(v * gain) > 127)
    return bytes(out), gain, clipped


def pad(blob: bytearray):
    blob += bytes(-len(blob) % ALIGN)


def convert(source: Path, output: Path, fps=DEFAULT_FPS, quality=DEFAULT_QUALITY, size=DEFAULT_SIZE,
            audio_rate=DEFAULT_AUDIO_RATE, audio=True, max_bytes=PARTITION_BYTES, compress=True):
    source = source.resolve()
    if not source.is_file():
        raise SystemExit(f'File not found: {source}')
    if source == output.resolve() or (output.exists() and source.samefile(output)):
        raise SystemExit('Choose an output file different from the source video.')
    if not 1 <= fps <= 60 or size != DEFAULT_SIZE or not 1000 <= audio_rate <= 48000:
        raise SystemExit('Expected 1–60 fps, 240 px frames and 1000–48000 Hz audio.')
    if not 0 < max_bytes <= PARTITION_BYTES:
        raise SystemExit(f'--max-bytes must be between 1 and {PARTITION_BYTES}.')
    frames = encode_frames(source, fps, size, quality, max_bytes)
    if not frames:
        raise SystemExit(f'No frames decoded from {source}')

    index_offset = HEADER.size
    blob = bytearray(index_offset + INDEX_ENTRY.size * len(frames))
    pad(blob)
    index = []
    for data in frames:
        index.append((len(blob), len(data)))
        blob += data
        pad(blob)

    audio_offset = audio_bytes = rate = 0
    if audio and has_audio(source):
        # Length follows the video: frame_count / fps seconds of audio.
        samples = round(len(frames) * audio_rate / fps)
        pcm, gain, clipped = extract_audio(source, audio_rate, samples, compress)
        audio_offset, audio_bytes, rate = len(blob), len(pcm), audio_rate
        blob += pcm
        pad(blob)
        print(f'Audio: gain x{gain * 256:.2f}, clipped samples {clipped} ({clipped / max(1, samples):.2%})')
    elif audio:
        print('No audio track found. Writing silent video.')

    HEADER.pack_into(blob, 0, MAGIC, VERSION, size, size, fps, len(frames),
                     index_offset, audio_offset, audio_bytes, rate)
    for i, entry in enumerate(index):
        INDEX_ENTRY.pack_into(blob, index_offset + i * INDEX_ENTRY.size, *entry)

    sizes = [len(f) for f in frames]
    print(f'Frames: {len(frames)} ({len(frames) / fps:.2f} s at {fps} fps, quality {quality}), '
          f'average {sum(sizes) / len(sizes) / 1024:.1f} KB, max {max(sizes) / 1024:.1f} KB')
    print(f'Audio: {audio_bytes / 1024:.1f} KB' + (f' ({rate} Hz, u8 mono)' if rate else ''))
    print(f'Total: {len(blob) / 1e6:.2f} MB ({len(blob)} B), {len(blob) / max_bytes:.1%} of partition ({max_bytes} B)')
    if len(blob) > max_bytes:
        raise SystemExit(f'media.bin needs {len(blob)} B, exceeding {max_bytes} B partition. '
                         f'Reduce --fps (currently {fps}) or --quality (currently {quality}).')
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(blob)
    print(f'Wrote {output}. Upload: esptool --chip esp32s3 write-flash 0x340000 {output}')
    return blob


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('input', type=Path)
    parser.add_argument('-o', '--output', type=Path, default=ROOT / 'build' / 'media.bin')
    parser.add_argument('--fps', type=int, default=DEFAULT_FPS)
    parser.add_argument('--quality', type=int, default=DEFAULT_QUALITY, choices=range(30, 96), metavar='30-95',
                        help=f'JPEG quality (default {DEFAULT_QUALITY})')
    parser.add_argument('--size', type=int, default=DEFAULT_SIZE, help='frame size in pixels (240)')
    parser.add_argument('--audio-rate', type=int, default=DEFAULT_AUDIO_RATE)
    parser.add_argument('--no-audio', action='store_true')
    parser.add_argument('--no-compress', action='store_true', help='disable dynamic range compression')
    parser.add_argument('--max-bytes', type=int, default=PARTITION_BYTES)
    args = parser.parse_args()
    convert(args.input, args.output, args.fps, args.quality, args.size, args.audio_rate,
            not args.no_audio, args.max_bytes, not args.no_compress)
