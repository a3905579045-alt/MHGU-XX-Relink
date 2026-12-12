"""Check bundled and external-game APK contents using only fixture files."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

PACK = Path(__file__).resolve().parents[1] / 'android' / 'apk.py'


class ApkTest(unittest.TestCase):
    def test_modes(self):
        with tempfile.TemporaryDirectory(prefix='mhgu-apk-') as tmp:
            root = Path(tmp)
            base, out, dex, libs = (root / name for name in ('base.apk', 'out.apk', 'classes.dex', 'lib'))
            with zipfile.ZipFile(base, 'w') as z:
                z.writestr('AndroidManifest.xml', b'manifest')
                z.writestr('assets/licenses/LICENSE.txt', b'license fixture')
            dex.write_bytes(b'dex fixture')
            for abi in ('arm64-v8a', 'x86_64'):
                d = libs / abi
                d.mkdir(parents=True)
                for name in ('libmain.so', 'libSDL3.so', 'libmhgugame.so', 'ignored.txt'):
                    (d / name).write_bytes(name.encode())
            for external in (False, True, False):
                subprocess.run([sys.executable, str(PACK), str(base), str(out), str(dex), str(libs)] +
                               (['--external-game'] if external else []), check=True)
                with zipfile.ZipFile(out) as z:
                    self.assertIsNone(z.testzip())
                    self.assertEqual(z.read('AndroidManifest.xml'), b'manifest')
                    self.assertEqual(z.read('classes.dex'), b'dex fixture')
                    self.assertIn('assets/licenses/LICENSE.txt', z.namelist())
                    for abi in ('arm64-v8a', 'x86_64'):
                        for name in ('libmain.so', 'libSDL3.so'):
                            self.assertEqual(z.read(f'lib/{abi}/{name}'), name.encode())
                            self.assertEqual(z.getinfo(f'lib/{abi}/{name}').compress_type, zipfile.ZIP_STORED)
                        self.assertEqual(f'lib/{abi}/libmhgugame.so' in z.namelist(), not external)
                        self.assertNotIn(f'lib/{abi}/ignored.txt', z.namelist())


if __name__ == '__main__':
    unittest.main()
