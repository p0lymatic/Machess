import importlib.util
import pathlib
import tempfile
import unittest

root = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('release', root / 'scripts/release_contract.py')
r = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r)

class Contract(unittest.TestCase):
    def test_strict_version_tag(self):
        self.assertEqual(r.version(), '0.2.0')
        r.check_tag('v0.2.0')
        for tag in ['0.2.0', 'v0.2', 'v00.2.0', 'v0.2.0-rc1', 'v0.2.1', 'v0.2.0\n']:
            with self.assertRaises(ValueError): r.check_tag(tag)

    def test_exact_targets(self):
        self.assertEqual(r.basename('0.2.0', 'leste', 'armhf'), 'machess_0.2.0_leste_armhf.deb')
        for platform, arch in [('desktop', 'armhf'), ('leste', 'armel'), ('leste/..', 'amd64')]:
            with self.assertRaises(ValueError): r.basename('0.2.0', platform, arch)

    def test_metadata_and_duplicates(self):
        with tempfile.TemporaryDirectory() as d:
            import subprocess
            p = pathlib.Path(d)
            stage = p / 'stage/DEBIAN'
            stage.mkdir(parents=True)
            (stage/'control').write_text('Package: machess\nVersion: 0.2.0\nArchitecture: amd64\nX-Machess-Platform: desktop\nMaintainer: Test\nDescription: fixture\n')
            deb = p/r.basename(r.version(), 'desktop', 'amd64')
            subprocess.run(['dpkg-deb', '--build', str(stage.parent), str(deb)], check=True, stdout=subprocess.DEVNULL)
            m = r.manifest([deb])
            self.assertEqual(m['assets'][0]['size'], deb.stat().st_size)
            self.assertEqual(len(m['assets'][0]['sha256']), 64)
            with self.assertRaises(ValueError): r.manifest([deb, deb])
            bad = p/'machess_0.2.0_leste_amd64.deb'
            bad.write_bytes(deb.read_bytes())
            with self.assertRaises(ValueError): r.manifest([bad])

if __name__ == '__main__': unittest.main()
