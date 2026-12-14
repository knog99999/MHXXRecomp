"""Run make gen on a pair of synthetic, single-instruction modules."""
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def module():
    # One ARM return, a MOD0 pointer and an empty dynamic table.
    data = bytearray(0x130)
    data[:4] = b'NSO0'
    struct.pack_into('<III', data, 0x10, 0x100, 0, 8)
    struct.pack_into('<III', data, 0x20, 0x108, 8, 0x20)
    struct.pack_into('<III', data, 0x30, 0x128, 0x28, 8)
    struct.pack_into('<III', data, 0x60, 8, 0x20, 8)
    struct.pack_into('<II4sI', data, 0x100, 0xe12fff1e, 8, b'MOD0', 0x20)
    return data


class MakeGenTest(unittest.TestCase):
    def test_game_paths(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
            game = Path(tmp) / 'game files'
            (game / 'exefs').mkdir(parents=True)
            for name in ('sdk', 'main'):
                (game / 'exefs' / name).write_bytes(module())
            for path in (game, game.relative_to(ROOT)):
                with self.subTest(game=path):
                    out = Path(tmp) / ('absolute' if path.is_absolute() else 'relative')
                    result = subprocess.run(['make', 'gen', 'PY=python3', f'GAME={path}', f'GEN={out}'],
                                            cwd=ROOT, text=True, capture_output=True)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    for name in ('sdk', 'main'):
                        self.assertTrue((out / name / f'{name}_000.c').is_file())


if __name__ == '__main__':
    unittest.main()
