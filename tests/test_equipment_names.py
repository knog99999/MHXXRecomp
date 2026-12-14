"""Exercise the equipment-name converter using synthetic message tables only."""

from pathlib import Path
import struct
import tempfile
import unittest

from tools import equipment_names as names


def gmd(stem, lines, language=0):
    payload = ('\0'.join(lines) + '\0').encode()
    header = struct.pack('<4s9I', b'GMD\0', 0x10302, language, 42, 0, 0,
                         len(lines), 0, len(payload), len(stem))
    return header + stem.encode() + b'\0' + payload


class EquipmentNamesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.mod = self.root / 'new mod'
        for stem, width in names.TABLES.items():
            base = ['old'] * width + ['line 1\r\nline 2'] * width
            translation = [f'이름{i}' for i in range(width)] + ['다른 설명'] * width
            (self.root / f'{stem}_jpn.gmd').write_bytes(gmd(stem, base * 2))
            (self.root / f'{stem}_eng.gmd').write_bytes(gmd(stem, translation * 2, 1))

    def build(self):
        return names.build(self.root, self.root, self.mod)

    def test_names_only_and_no_overwrite(self):
        weapon = self.root / 'weapon00MsgData_eng.gmd'
        data = gmd('weapon00MsgData', ['이름', '설명', 'untranslated', '설명'], 1)
        weapon.write_bytes(data)
        self.assertEqual(self.build(), 37)
        out = self.mod / 'romfs/nativeNX/table'
        self.assertEqual(len(list(out.iterdir())), 15)
        self.assertFalse((out / 'weapon05MsgData_jpn.gmd').exists())
        description = 'line 1\r\nline 2'
        self.assertEqual((out / 'weapon00MsgData_jpn.gmd').read_bytes(),
                         gmd('weapon00MsgData', ['이름', description, 'old', description]))
        self.assertEqual((out / 'armorSeriesData_jpn.gmd').read_bytes(),
                         gmd('armorSeriesData', (['이름0', '이름1', '이름2', '이름3', '이름4']
                                                + [description] * 5) * 2))
        self.assertEqual(weapon.read_bytes(), data)
        with self.assertRaises(FileExistsError):
            self.build()

    def test_bad_input_leaves_no_partial_mod(self):
        stem = 'weapon14MsgData'
        path = self.root / f'{stem}_eng.gmd'
        for case, data in {
            'short': b'GMD',
            'truncated': path.read_bytes()[:-1],
            'wrong table': gmd('weapon00MsgData', ['이름', '설명'] * 2),
            'wrong count': gmd(stem, ['이름', '설명']),
            'multiline name': gmd(stem, ['줄\n바꿈', '설명'] * 2),
            'no Korean names': gmd(stem, ['name', '설명'] * 2),
        }.items():
            with self.subTest(case=case):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    self.build()
                self.assertFalse(self.mod.exists())
        path.unlink()
        with self.assertRaises(FileNotFoundError):
            self.build()
        self.assertFalse(self.mod.exists())
        self.assertFalse(list(self.root.glob('.names-*')))
