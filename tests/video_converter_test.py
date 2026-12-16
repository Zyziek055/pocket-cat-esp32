"""Check the media.bin layout: header, aligned index, baseline 4:2:0 frames and 8-bit audio."""
from io import BytesIO
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, JpegImagePlugin

TOOL = Path(__file__).resolve().parents[1] / 'tools' / 'convert_video.py'
HEADER = struct.Struct('<4sHHHHIIIII')
DURATION = 1.5


class VideoConverterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.folder = Path(temporary.name)
        cls.video = cls.folder / 'clip.mp4'
        # Landscape 320x180 at 30 fps: the converter must crop the centre and resample to 20 fps.
        # Left half red, right half blue, so a correct centre crop shows both halves.
        subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y',
                        '-f', 'lavfi', '-i', f'color=red:s=160x180:r=30:d={DURATION}',
                        '-f', 'lavfi', '-i', f'color=blue:s=160x180:r=30:d={DURATION}',
                        '-f', 'lavfi', '-i', f'sine=frequency=1000:sample_rate=44100:duration={DURATION}',
                        '-filter_complex', '[0:v][1:v]hstack[v]', '-map', '[v]', '-map', '2:a',
                        '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-ac', '2',
                        str(cls.video)], check=True)

    def run_tool(self, name, *args):
        output = self.folder / name
        result = subprocess.run([sys.executable, str(TOOL), str(self.video), '-o', str(output), *args],
                                capture_output=True, text=True)
        return result, output

    def parse(self, output):
        data = output.read_bytes()
        header = HEADER.unpack_from(data)
        index = [struct.unpack_from('<II', data, header[6] + 8 * i) for i in range(header[5])]
        return data, header, index

    def test_frames_and_audio(self):
        result, output = self.run_tool('media.bin')
        self.assertEqual(result.returncode, 0, result.stderr)
        data, header, index = self.parse(output)
        magic, version, width, height, fps, count, index_offset, audio_offset, audio_bytes, rate = header
        self.assertEqual((magic, version, width, height, fps), (b'TMV1', 1, 240, 240, 20))
        self.assertEqual(index_offset, 32)
        self.assertEqual(count, round(DURATION * fps))
        end = index_offset + 8 * count
        for offset, size in index:
            self.assertEqual(offset % 4, 0)
            self.assertGreaterEqual(offset, end)  # monotonic, no overlap
            end = offset + size
            self.assertLessEqual(end, len(data))
            jpeg = data[offset:end]
            self.assertTrue(jpeg.startswith(b'\xff\xd8') and jpeg.endswith(b'\xff\xd9'))
            self.assertIn(b'\xff\xc0', jpeg)  # SOF0, baseline sequential
            with Image.open(BytesIO(jpeg)) as frame:
                self.assertEqual(frame.size, (240, 240))
                self.assertEqual(JpegImagePlugin.get_sampling(frame), 2)  # 4:2:0
                self.assertFalse(frame.info.get('progressive'))
                frame.load()
                left, right = frame.getpixel((30, 120)), frame.getpixel((210, 120))
                self.assertGreater(left[0], 200)
                self.assertLess(left[2], 60)
                self.assertGreater(right[2], 200)
                self.assertLess(right[0], 60)
        self.assertEqual(rate, 8000)
        self.assertEqual(audio_offset % 4, 0)
        self.assertGreaterEqual(audio_offset, end)
        self.assertEqual(audio_bytes, round(count / fps * rate))
        self.assertLessEqual(audio_offset + audio_bytes, len(data))
        pcm = data[audio_offset:audio_offset + audio_bytes]
        # The tone is normalised close to full scale around 128 (the compressor's attack
        # overshoot sets the reference, so the steady tone lands a little below 0.95).
        middle = pcm[len(pcm) // 4: 3 * len(pcm) // 4]
        self.assertGreater(max(middle), 232)
        self.assertLess(min(middle), 24)
        self.assertAlmostEqual(sum(middle) / len(middle), 128, delta=3)
        self.assertEqual(len(data) % 4, 0)

    def test_no_audio(self):
        result, output = self.run_tool('silent.bin', '--no-audio', '--fps', '10', '--quality', '60')
        self.assertEqual(result.returncode, 0, result.stderr)
        data, header, index = self.parse(output)
        self.assertEqual(header[4], 10)
        self.assertEqual(header[5], round(DURATION * 10))
        self.assertEqual(header[7:], (0, 0, 0))
        offset, size = index[-1]
        self.assertLessEqual(len(data) - (offset + size), 3)  # only alignment padding after the last frame

    def test_reject_unsupported_settings(self):
        for option, value in [('--fps', '0'), ('--fps', '61'), ('--size', '480'),
                              ('--audio-rate', '999'), ('--max-bytes', '5000000')]:
            with self.subTest(option=option, value=value):
                result, output = self.run_tool('invalid.bin', option, value)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(output.exists())

    def test_protect_source(self):
        original = self.video.read_bytes()
        result, _ = self.run_tool(self.video.name)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.video.read_bytes(), original)

    def test_too_big(self):
        result, output = self.run_tool('huge.bin', '--max-bytes', '10000')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('--fps', result.stderr)
        self.assertFalse(output.exists())


if __name__ == '__main__':
    unittest.main()
