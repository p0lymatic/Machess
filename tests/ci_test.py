#!/usr/bin/env python3
"""CI helper behavior tests; no Docker build, GitHub write, or network."""
import importlib.util
import pathlib
import tempfile
import unittest
from unittest.mock import patch

root=pathlib.Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('draft',root/'scripts/draft_release.py')
draft=importlib.util.module_from_spec(spec)
import sys
sys.path.insert(0,str(root/'scripts'))
spec.loader.exec_module(draft)
class CI(unittest.TestCase):
    def test_draft_requires_complete_matrix_and_exact_tag(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            with self.assertRaises(ValueError): draft.prepare(p,'v0.2.0')
            with self.assertRaises(ValueError): draft.prepare(p,'v0.2.1')
    def test_complete_real_package_matrix(self):
        import subprocess,json,hashlib
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)
            for platform,arch in draft.contract.TARGETS:
                stage=p/(platform+'-'+arch)/'DEBIAN';stage.mkdir(parents=True)
                (stage/'control').write_text(f'Package: machess\nVersion: {draft.contract.version()}\nArchitecture: {arch}\nX-Machess-Platform: {platform}\nMaintainer: Fixture\nDescription: inert CI contract test\n')
                deb=p/draft.contract.basename(draft.contract.version(),platform,arch)
                subprocess.run(['dpkg-deb','--root-owner-group','--build',str(stage.parent),str(deb)],check=True,stdout=subprocess.DEVNULL)
            assets=draft.prepare(p,'v'+draft.contract.version())
            self.assertEqual(len(assets),5)
            manifest=json.loads((p/'machess-update.json').read_text())
            for a in manifest['assets']:
                self.assertEqual(a['sha256'],hashlib.sha256((p/a['name']).read_bytes()).hexdigest())
            self.assertEqual(len((p/'SHA256SUMS').read_text().splitlines()),4)
    def test_draft_never_creates_tag_or_public_release(self):
        args=draft.create_args('v0.2.0',[pathlib.Path('a.deb')],pathlib.Path('notes.md'))
        self.assertIn('--draft',args)
        self.assertIn('--verify-tag',args)
        self.assertIn('--latest=false',args)
        self.assertEqual(args[:3],['gh','release','create'])
    def test_workflow_has_no_write_on_validation(self):
        import yaml
        w=yaml.safe_load((root/'.github/workflows/ci.yml').read_text())
        self.assertEqual(w['permissions'],{'contents':'read'})
        self.assertEqual(w['jobs']['draft']['needs'],['build'])
        self.assertEqual(w['jobs']['draft']['permissions'],{'contents':'write','actions':'read'})
        self.assertEqual(len(w['jobs']['build']['strategy']['matrix']['include']),3)
        text=(root/'.github/workflows/ci.yml').read_text()
        self.assertNotIn('pull_request_target',text)
        self.assertNotIn('secrets.',text.replace('secrets.GITHUB_TOKEN',''))
if __name__=='__main__':unittest.main()
