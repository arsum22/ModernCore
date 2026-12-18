import struct as st
import tempfile
import unittest
from pathlib import Path

import visual_audit as va


def chunk(kind, payload):
    return st.pack('<III', kind, len(payload), 0x1803FFFF) + payload


def txd(n=8, levels=1):
    native = st.pack('<II32s32sIIHHBBBB', 9, 0, b'leaf', b'', 0, 0x31545844, 4, 4, 16, levels, 4, 1)
    native += st.pack('<I', n) + bytes(n)
    return chunk(22, chunk(1, st.pack('<HH', 1, 2)) + chunk(21, chunk(1, native)))


def dff(index=2, material=0, coord=0.0, alpha=255, first=0, plugin=b"", extra_morph=b""):
    data = st.pack('<4I', 0x0e, 1, 3, 1+int(bool(extra_morph))) + bytes((255, 255, 255, alpha)) * 3
    data += st.pack('<6f', 0, 0, 1, 0, 0, 1) + st.pack('<4H', first, 1, material, index)
    data += st.pack('<4fII9f', 0, 0, 0, 1, 1, 0, coord, 0, 0, 1, 0, 0, 0, 1, 0)
    tex = chunk(6, chunk(1, bytes(4)) + chunk(2, b'leaf\0') + chunk(2, b'\0'))
    mat = chunk(7, chunk(1, st.pack('<4I', 0, 0xffffffff, 0, 1)) + tex)
    geo = chunk(15, chunk(1, data + extra_morph) + chunk(8, chunk(1, st.pack('<Ii', 1, -1)) + mat) + chunk(3, plugin))
    return chunk(16, chunk(26, chunk(1, st.pack('<I', 1)) + geo))


class TestScan(unittest.TestCase):
    def checks(self, name, data):
        report = va.Audit('test')
        report.inspect(name, data)
        return {f[1] for f in report.rows}

    def test_good(self):
        self.assertNotIn('geometry.index', self.checks('tree.dff', dff()))
        self.assertEqual(set(), self.checks('leaf.txd', txd()))

    def test_bounds(self):
        self.assertIn('geometry.index', self.checks('tree.dff', dff(index=3)))
        self.assertIn('geometry.material', self.checks('tree.dff', dff(material=1)))
        self.assertIn('geometry.position', self.checks('tree.dff', dff(coord=float('nan'))))
        self.assertIn('color.invisible', self.checks('tree.dff', dff(alpha=0)))
        self.assertIn('rw.size', self.checks('tree.dff', dff()[:-1]))

    def test_compression(self):
        self.assertIn('texture.block_size', self.checks('leaf.txd', txd(4)))
        self.assertIn('texture.mip_bounds', self.checks('leaf.txd', txd(8, 2)))

    def test_missing_tail_and_unused_vertices(self):
        native = st.pack('<II32s32sIIHHBBBB', 9, 0, b'a', b'', 0, 0x31545844, 4, 4, 16, 3, 4, 8)
        tex = chunk(22, chunk(21, chunk(1, native + st.pack('<I', 8) + bytes(16))))
        self.assertEqual(self.checks('x.txd', tex), {'texture.empty_tail'})
        tri = dff(coord=float('nan'), first=1)
        self.assertIn('geometry.position.unused', self.checks('x.dff', tri))

    def test_reference_only_in_bin_mesh(self):
        mesh = chunk(0x50e, st.pack('<8I', 0, 1, 3, 3, 0, 2, 0, 1))
        tri = dff(coord=float('nan'), first=1, plugin=mesh)
        self.assertEqual(self.checks('x.dff', tri), {'geometry.degenerate', 'geometry.position'})

    def test_one_morph_cannot_hide_invalid_referenced_vertex(self):
        morph = st.pack('<4fII9f', 0, 0, 0, 1, 1, 0, 0, 0, 0, float('nan'), 0, 0, 0, 1, 0)
        tri = dff(coord=float('nan'), extra_morph=morph)
        a = va.Audit('test')
        a.inspect('tree.dff', tri)
        self.assertIn('nonfinite 2, referenced 2', str(a.rows))

    def test_unknown_mesh_does_not_prove_unused_vertex(self):
        tri = dff(coord=float('nan'), first=1, plugin=chunk(0x50e, st.pack('<3I', 0, 1, 4)))
        self.assertEqual(self.checks('x.dff', tri), {'geometry.degenerate', 'unsupported', 'geometry.position.unknown'})

    def test_empty_roots_are_not_counted_as_scanned(self):
        for name, kind in [('x.dff', 16), ('x.txd', 22)]:
            self.assertIn('rw.size', self.checks(name, chunk(kind, b'')))

    def test_effects_and_log(self):
        a = va.Audit('test')
        a.inspect('a.fx', b'// register(s16)\n sampler s : register(s14); /*register(s0)*/ ps_3_0')
        self.assertEqual(a.effects, [['a.fx', 'ps_3_0', '14']])
        self.assertEqual(a.stats['effects_upper_slots'], 1)
        self.assertIn('runtime.device_lost', self.checks('ModernCore.log', b'DXGI_ERROR_DEVICE_HUNG'))

    def test_skin_and_bones(self):
        bad = bytes((2, 0, 1, 0)) + bytes((2, 0, 0, 0))*3
        bad += st.pack('<4f', 1.0, -0.1, 0, 0)*3 + bytes(128)
        self.assertEqual(self.checks('x.dff', dff(plugin=chunk(0x116, bad))),
                         {'skin.weights', 'skin.bone', 'skin.sum'})

    def test_damaged_file_does_not_break_walk(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t)
            (p / 'a.dff').write_bytes(dff()[:-5])
            (p / 'b.txd').write_bytes(txd())
            a = va.Audit('test')
            a.walk(p)
            self.assertEqual(a.stats['textures'], 1)
            self.assertEqual(a.stats['read_dff'], 0)
            self.assertEqual(a.rows[0][:2], ('coverage', 'rw.size'))

    def test_unknown_and_archive(self):
        self.assertIn('unsupported', self.checks('x.dff', b'custom'))
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / 'demo.img'
            entry = st.pack('<IHH24s', 1, 1, 0, b'small.txd')
            p.write_bytes((b'VER2' + st.pack('<I', 1) + entry).ljust(2048, b'\0') + txd().ljust(2048, b'\0'))
            a = va.Audit('test')
            a.walk(Path(t))
            self.assertEqual(a.stats['textures'], 1)
            self.assertFalse(a.rows)
            p.write_bytes(p.read_bytes()[:2048])
            b = va.Audit('test')
            b.walk(Path(t))
            self.assertIn('img.bounds', {r[1] for r in b.rows})

    def test_material_lookup(self):
        a = va.Audit('test')
        a.inspect('tree.dff', dff())
        a.inspect('parent.txd', txd())
        a.inspect('gta.ide', b'objs\n1, tree, child, 1, 100, 0\nend\ntxdp\nchild, parent\nend\n')
        a.finish()
        self.assertEqual(a.stats['refs_resolved'], 1)

    def test_no_cross_client_or_invented_dependency(self):
        a = va.Audit('test')
        a.inspect('tree.dff', dff())
        a.finish()
        self.assertEqual(a.stats['refs_unmapped'], 1)
        self.assertNotIn('refs.unresolved', {r[1] for r in a.rows})


if __name__ == '__main__':
    unittest.main()
