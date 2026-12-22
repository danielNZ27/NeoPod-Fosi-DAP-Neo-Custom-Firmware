import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools'))
import build_neo_image as builder  # noqa: E402

SOURCE = REPO / 'release' / 'DP3_V184.IMG'
COMPANIONS = REPO / 'release' / 'sd-card' / '.echo'


class RebaseTests(unittest.TestCase):
    def build(self, directory, base, date):
        output = Path(directory) / 'DP3_V199.IMG'
        result = subprocess.run(
            [sys.executable, str(REPO / 'tools' / 'build_neo_image.py'), '--base', base,
             '--date', date, '--version', '199', '--from-image', str(SOURCE),
             '--companions', str(COMPANIONS), '--output', str(output)],
            capture_output=True, text=True, check=False)
        return result, output

    def test_every_base_keeps_the_program_and_the_stock_payload(self):
        for base in builder.STOCK_BASES:
            with self.subTest(base=base), tempfile.TemporaryDirectory() as directory:
                result, output = self.build(directory, base, '20261231')
                self.assertEqual(0, result.returncode, result.stderr)
                stock = builder.load_stock(base)
                image = builder.checked_image(output, 'Output')
                self.assertEqual(builder.firmware_from_image(builder.checked_image(SOURCE, 'Source')),
                                 builder.firmware_from_image(image))
                self.assertEqual(stock.modules[1:], image.modules[1:])
                allowed = [(0, 0x228)]
                for kind in ('code', 'data'):
                    start = stock.l2f(stock.modules[0][kind + '_load'])
                    allowed.append((start, start + stock.modules[0][kind + '_len']))
                position = 0
                for start, end in sorted(allowed) + [(stock.fw_len, None)]:
                    self.assertEqual(stock.d[position:start], image.d[position:start])
                    position = end

    def test_date_not_newer_than_stock_is_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            result, output = self.build(directory, '162', '20261117')
            self.assertNotEqual(0, result.returncode)
            self.assertIn('must be newer than stock', result.stderr)
            self.assertFalse(output.exists())


if __name__ == '__main__':
    unittest.main()
