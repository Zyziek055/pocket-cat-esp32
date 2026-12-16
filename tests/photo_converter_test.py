"""Check baseline JPEG encoding, gallery framing and opt-in lottery membership."""
from io import BytesIO
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, JpegImagePlugin

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from convert_photos import convert


class PhotoConverterTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        self.header = self.folder / 'Photos.h'

    def generate(self):
        convert(self.folder, self.header)
        return self.header.read_text()

    def test_protect_source(self):
        source = self.folder / 'source.jpg'
        Image.new('RGB', (12, 12)).save(source)
        original = source.read_bytes()
        os.link(source, self.header)
        with self.assertRaisesRegex(SystemExit, 'source photos'):
            self.generate()
        self.assertEqual(source.read_bytes(), original)

    def test_gallery_index_limit(self):
        for i in range(257):
            (self.folder / f'{i}.jpg').touch()
        with self.assertRaisesRegex(SystemExit, '256'):
            self.generate()
        self.assertFalse(self.header.exists())

    def test_empty_and_gallery_only(self):
        header = self.generate()
        self.assertIn('constexpr int PHOTO_COUNT = 0;', header)
        self.assertIn('LOTTERY_PHOTO_COUNT = 0;', header)
        Image.new('RGB', (12, 12)).save(self.folder / 'portrait.jpg')
        (self.folder / 'lottery').mkdir()
        header = self.generate()
        self.assertIn('constexpr int PHOTO_COUNT = 1;', header)
        self.assertIn('GALLERY_PHOTO_COUNT = 1;', header)
        self.assertIn('LOTTERY_PHOTO_COUNT = 0;', header)

    def test_jpegs_and_lottery_indices(self):
        image = Image.new('RGB', (240, 120), 'green')
        image.paste('yellow', (0, 0, 120, 60))
        image.save(self.folder / 'private.png')
        lottery = self.folder / 'lottery'
        lottery.mkdir()
        # EXIF 6 swaps dimensions, making the source portrait a landscape.
        rotated = Image.new('RGB', (60, 120), 'blue')
        rotated.paste('red', (0, 0, 60, 60))
        orientation = Image.Exif()
        orientation[274] = 6
        rotated.save(lottery / 'dog.jpg', exif=orientation)
        Image.new('RGB', (80, 160), 'red').save(lottery / 'cat.png')
        header = self.generate()
        self.assertEqual(header, self.generate())
        self.assertIn('constexpr int PHOTO_COUNT = 3;', header)
        self.assertIn('GALLERY_PHOTO_COUNT = 1;', header)
        self.assertIn('LOTTERY_PHOTO_COUNT = 2;', header)
        self.assertIn('LOTTERY_PHOTO_INDICES[] = {1, 2};', header)
        # Gallery photos fit 240x224; lottery photos fit the card interior (222 - 2*5 = 212).
        for i, (width, height) in enumerate([(240, 120), (106, 212), (212, 106)]):
            self.assertIn(f'{{photo_{i}, sizeof(photo_{i}), {width}, {height}}}', header)
            body = re.search(rf'photo_{i}\[\] PROGMEM = \{{([^}}]*)\}}', header)[1]
            data = bytes(int(value, 16) for value in re.findall(r'0x[\da-f]+', body))
            self.assertIn(b'\xff\xc0', data)  # SOF0, baseline sequential JPEG
            with Image.open(BytesIO(data)) as decoded:
                self.assertEqual(decoded.format, 'JPEG')
                self.assertEqual(decoded.size, (width, height))
                self.assertEqual(JpegImagePlugin.get_sampling(decoded), 2)  # 4:2:0
                self.assertFalse(decoded.info.get('progressive'))
                self.assertFalse(decoded.getexif())
                decoded.load()
                if i == 0:
                    self.assertGreater(decoded.getpixel((20, 20))[0], 245)
                    self.assertLess(decoded.getpixel((220, 100))[0], 10)
                if i == 2:
                    # Clockwise EXIF rotation puts the blue half on the left.
                    self.assertGreater(decoded.getpixel((20, 53))[2], 245)
                    self.assertGreater(decoded.getpixel((192, 53))[0], 245)


if __name__ == '__main__':
    unittest.main()
