#!/usr/bin/env python3
"""Test of the ink reader's word list tool (ctest tools.InkReaderWords): tools/full_words.py in its repository.

The list made from the Newton's own word lists is the one in use since
2026-12-15: its size, its frequent words' bonuses, nothing outside the
reader's alphabet; a damaged list is refused.  The build's own (BUILT, else not
looked at) is the same, and a reMarkable package takes that one before the folder's.
Invocation: python3 tools/recognition/test_inkreader_words.py <ink-reader>/tools/full_words.py [BUILT words.tsv]
"""
import subprocess, sys, tempfile, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/remarkable'))
from package import reader_files  # noqa: E402
TOOL = sys.argv.pop(1) if len(sys.argv) > 1 else sys.exit(__doc__)
BUILT = Path(sys.argv.pop(1)) if len(sys.argv) > 1 and not sys.argv[1].startswith('-') else None


def run(*args):
    return subprocess.run([sys.executable, str(TOOL), *map(str, args)], capture_output=True, text=True)


class LexiconWords(unittest.TestCase):
    def test_the_list_in_use(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / 'words.tsv'
            r = run('--lexicons', ROOT / 'romsrc/lexicons', '-o', out)
            self.assertEqual(r.returncode, 0, r.stderr)
            lines = out.read_text(encoding='ascii').splitlines()
            self.assertEqual(lines[-1], '\t73831')
            words = dict(l.partition('\t')[::2] for l in lines[:-1])
            self.assertEqual(len(words), 73831)
            self.assertEqual(words['about'], '4.5')			# class 3
            self.assertEqual(words['according'], '3')			# class 2
            self.assertEqual(words['zytec'], '')				# none
            self.assertNotIn('abandonné', words)				# not in the alphabet
            self.assertFalse(any(w != w.lower() for w in words))

    @unittest.skipUnless(BUILT, 'no list of the build named')
    def test_the_builds(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / 'words.tsv'
            r = run('--lexicons', ROOT / 'romsrc/lexicons', '-o', out)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(BUILT.read_bytes(), out.read_bytes())

    def test_packaged(self):
        with tempfile.TemporaryDirectory() as tmp:
            built = Path(tmp) / 'inkreader/words.tsv'
            built.parent.mkdir()
            built.touch()
            newton, network = str(Path(tmp) / 'newton'), str(Path('files/model.bin'))
            self.assertEqual(reader_files(newton, 'files'), (network, str(built)))
            built.unlink()                              # (the folder's only where the build made none)
            self.assertEqual(reader_files(newton, 'files'), (network, str(Path('files/words.tsv'))))

    def test_damaged_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / 'bad.txt'
            bad.write_text('word\t1\nWord\t2\n', encoding='ascii')
            r = run(bad, '-o', Path(tmp) / 'out.tsv')
            self.assertNotEqual(r.returncode, 0)
            r = run(bad, '--lexicons', ROOT / 'romsrc/lexicons', '-o', Path(tmp) / 'out.tsv')
            self.assertNotEqual(r.returncode, 0)


if __name__ == '__main__':
    unittest.main()
