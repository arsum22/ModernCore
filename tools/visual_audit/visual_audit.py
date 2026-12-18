"""Read-only GTA SA asset audit. No client code is loaded. Requires Python 3.10+ and numpy."""
import argparse
import csv
import json
import mmap
import os
import re
import struct
from collections import Counter, defaultdict
from pathlib import Path

try:
    import numpy as np
except ModuleNotFoundError as e:
    raise SystemExit("Visual audit requires NumPy. Run python -m pip install numpy") from e


class Invalid(ValueError):
    pass


def u32(b, i=0):
    return struct.unpack_from('<I', b, i)[0]


def label(b):
    return bytes(b).split(b'\0')[0].decode('cp1251', 'replace').strip().casefold()


def version(x):
    return (((x >> 14) & 0x3ff00) + 0x30000 | ((x >> 16) & 63)) if x >> 16 else x << 8


def chunks(b):
    pos = 0
    while pos < len(b):
        if len(b) - pos < 12:
            if any(b[pos:]):
                raise Invalid('truncated header at +%x' % pos)
            return
        typ, size, lib = struct.unpack_from('<III', b, pos)
        pos += 12
        if typ == size == lib == 0:
            if any(b[pos:]):
                raise Invalid('zero chunk with trailing data')
            return
        if size > len(b) - pos:
            raise Invalid('chunk %x size %d > %d' % (typ, size, len(b) - pos))
        yield typ, b[pos:pos+size], version(lib)
        pos += size


def first(parts, kind):
    return next((b for k, b, v in parts if k == kind), None)


def vec(b, pos, n, dtype):
    if pos < 0 or n < 0 or pos + n * np.dtype(dtype).itemsize > len(b):
        raise Invalid('out of bounds at +%x, count %d' % (pos, n))
    return np.frombuffer(b, dtype, n, pos)


def bounded(b, pos, n):
    if pos < 0 or n < 0 or n > len(b) - pos:
        raise Invalid('range +%x length %d' % (pos, n))
    return b[pos:pos+n]


def mip_bytes(fmt, w, h):
    if fmt in (b'DXT1', b'ATI1', b'BC4U'):
        return max(1, (w+3)//4) * max(1, (h+3)//4) * 8
    if fmt in (b'DXT2', b'DXT3', b'DXT4', b'DXT5', b'ATI2', b'BC5U'):
        return max(1, (w+3)//4) * max(1, (h+3)//4) * 16
    return None


class Audit:
    def __init__(self, client):
        self.client = client
        self.stats, self.rows, self.path = Counter(), [], ''
        self.tex = defaultdict(set)
        self.materials = []
        self.models = defaultdict(set)
        self.parents = defaultdict(set)
        self.effects = []
        self.opaque = Counter()
        self.issues = set()
        self.partial = set()

    def flag(self, kind, text, grade='invalid'):
        key = (self.path, kind, str(text))
        if key not in self.issues:
            self.issues.add(key)
            self.rows.append((grade, kind, self.path, str(text)))

    def unsupported(self, why):
        self.partial.add(('unsupported', self.path))
        self.opaque[why] += 1
        self.flag('unsupported', why, 'coverage')

    def material_list(self, b, num):
        if b is None:
            return None
        parts = list(chunks(b))
        meta = first(parts, 1)
        if meta is None or len(meta) < 4:
            raise Invalid('material list')
        count = u32(meta)
        idx = vec(meta, 4, count, '<i4')
        mats = [p for k, p, v in parts if k == 7]
        if (idx < -1).any() or (idx >= np.arange(count)).any() or (idx == -1).sum() != len(mats):
            self.flag('geometry.material_list', f'geo {num}, declared {count}, inline {len(mats)}')
        for n, mat in enumerate(mats):
            self.stats['materials'] += 1
            children = list(chunks(mat))
            info = first(children, 1)
            if info is None or len(info) < 16:
                raise Invalid('material header')
            if info[7] == 0:
                self.flag('material.alpha_zero', f'geo {num}, material {n}', 'review')
            t = first(children, 6)
            if t is None:
                if u32(info, 12):
                    self.flag('material.texture', f'geo {num}, material {n}')
                continue
            names = [label(s) for kind, s, _ in chunks(t) if kind == 2]
            if names and names[0]:
                self.materials.append((self.path, self.stem, names[0]))
            else:
                self.flag('material.empty_name', f'geo {num}, material {n}', 'review')
        return count

    def geometry(self, payload, num):
        self.stats['geometries'] += 1
        parts = list(chunks(payload))
        info = next(((b, v) for k, b, v in parts if k == 1), None)
        if not info:
            raise Invalid('no geometry struct')
        b, ver = info
        flags, nt, nv, nm = struct.unpack_from('<4I', b)
        where = f'geo {num}'
        nmats = self.material_list(first(parts, 8), num)
        if flags & 0x01000000:
            self.unsupported('native platform geometry')
            return
        if nv == 0:
            self.stats['empty_geometries'] += 1
            return
        pos = 16 + (12 if ver < 0x34000 else 0)
        self.stats['vertices'] += nv
        self.stats['triangles'] += nt
        bad = {}
        references = []
        complete = True
        if flags & 8:
            rgba = vec(b, pos, nv*4, 'u1').reshape(-1, 4)
            if not rgba[:, 3].any():
                self.flag('color.invisible', where, 'review')
            if not rgba[:, :3].any():
                self.flag('color.black', where, 'review')
            pos += nv*4
        uv = ((flags >> 16) & 255) or (2 if flags & 128 else 1 if flags & 4 else 0)
        if uv:
            uv_finite = np.isfinite(vec(b, pos, nv*2*uv, '<f4'))
            if not uv_finite.all():
                bad['geometry.uv'] = ~uv_finite.reshape(uv, nv, 2).all(axis=(0, 2))
            pos += nv*uv*8
        if nt:
            faces = vec(b, pos, nt*4, '<u2').reshape(-1, 4)
            pos += nt*8
            references.extend([faces[:,0], faces[:,1], faces[:,3]])
            high = max(faces[:, 0].max(), faces[:, 1].max(), faces[:, 3].max())
            if high >= nv:
                self.flag('geometry.index', f'{where}, vertex {high}, count {nv}')
            if nmats is not None and int(faces[:, 2].max()) >= nmats:
                self.flag('geometry.material', f'{where}, id {faces[:,2].max()}, count {nmats}')
            if ((faces[:, 0] == faces[:, 1]) | (faces[:, 0] == faces[:, 3]) | (faces[:, 1] == faces[:, 3])).all():
                self.flag('geometry.degenerate', where, 'review')
        if not nm:
            self.flag('geometry.no_morph', where, 'review')
        for i in range(nm):
            x, y, z, r, verts, norms = struct.unpack_from('<ffffII', b, pos)
            pos += 24
            if not np.isfinite([x, y, z, r]).all() or r < 0:
                self.flag('geometry.bounds', f'{where}, morph {i}')
            if verts:
                xyz = vec(b, pos, nv*3, '<f4').reshape(-1, 3)
                pos += nv*12
                if not np.isfinite(xyz).all():
                    bad['geometry.position'] = bad.get('geometry.position', False) | ~np.isfinite(xyz).all(axis=1)
                elif i == 0 and r >= 0:
                    # Compressed vertices and exporter rounding may slightly exceed an authored extent.
                    delta = xyz.astype('f8') - (x, y, z)
                    far = np.sqrt(np.einsum('ij,ij->i', delta, delta).max())
                    if far > r * 1.02 + 0.01:
                        self.flag('geometry.culling', f'{where}, radius {r:.4g} / vertex {far:.4g}', 'review')
            elif i == 0:
                self.flag('geometry.no_vertices', where, 'review')
            if norms:
                normal = vec(b, pos, nv*3, '<f4')
                pos += nv*12
                if not np.isfinite(normal).all():
                    bad['geometry.normal'] = bad.get('geometry.normal', False) | ~np.isfinite(normal.reshape(-1,3)).all(axis=1)
                elif not normal.any():
                    self.flag('geometry.zero_normal', where, 'review')
        for kind, ext, _ in parts:
            if kind != 3:
                continue
            for plug, data, ver in chunks(ext):
                if plug == 0x116:
                    self.skin(data, nv, where)
                if plug == 0x253f2f9 and len(data) >= 4 and u32(data):
                    self.stats['night_colors'] += 1
                    if len(data) < 4+nv*4:
                        self.flag('color.night_count', where)
                    elif not vec(data, 4, nv*4, 'u1').reshape(-1, 4)[:, :3].any():
                        self.flag('color.night_black', where, 'review')
                if plug == 0x50e:
                    if not self.bin_mesh(data, nv, nmats, where, references):
                        complete = False
        if bad:
            used = np.zeros(nv, dtype=bool)
            for indices in references:
                used[indices[indices < nv]] = True
            for code, mask in bad.items():
                count = int(np.count_nonzero(used & mask))
                detail = f'{where}, nonfinite {int(mask.sum())}, referenced {count}'
                if count:
                    self.flag(code, detail)
                elif not complete:
                    self.flag(code+'.unknown', detail, 'coverage')
                else:
                    self.flag(code+'.unused', detail, 'review')

    def skin(self, b, nv, where):
        self.stats['skins'] += 1
        bones, used, maxw, _ = struct.unpack_from('4B', b)
        pos = 4 + used
        index = vec(b, pos, nv*4, 'u1')
        weights = vec(b, pos + nv*4, nv*4, '<f4')
        if not np.isfinite(weights).all() or (weights < 0).any():
            self.flag('skin.weights', where)
        if ((weights > 0) & (index >= bones)).any():
            self.flag('skin.bone', f'{where}, bones {bones}')
        if (np.abs(weights.reshape(-1, 4).sum(axis=1) - 1) > 0.01).any():
            self.flag('skin.sum', where, 'review')
        if bones > 0 and len(b) < pos + nv*20 + 64*bones:
            self.flag('skin.matrices', where)

    def bin_mesh(self, b, nv, nmats, where, references):
        flags, count, total = struct.unpack_from('<III', b)
        if len(b) != 12 + 8*count + 4*total:
            self.unsupported('nonstandard bin mesh')
            return False
        pos = 12
        for _ in range(count):
            n, mat = struct.unpack_from('<II', b, pos)
            pos += 8
            indices = vec(b, pos, n, '<u4')
            references.append(indices)
            if n and int(indices.max()) >= nv:
                self.flag('mesh.index', f'{where}, vertex {indices.max()}, count {nv}')
            if n and nmats is not None and mat >= nmats:
                self.flag('mesh.material', f'{where}, id {mat}, count {nmats}')
            pos += 4*n
        if pos != len(b):
            self.flag('mesh.count', where)
            return False
        return True

    def clump(self, b):
        chunks_in = list(chunks(b))
        fr = first(chunks_in, 14)
        frames = None
        if fr is not None:
            header = first(chunks(fr), 1)
            if header is None:
                raise Invalid('frame list')
            frames = u32(header)
            if frames:
                items = vec(header, 4, frames*14, '<i4').reshape(-1, 14)
                if ((items[:, 12] < -1) | (items[:, 12] >= np.arange(frames))).any():
                    self.flag('frame.parent', f'{frames} frames', 'review')
                if not np.isfinite(items[:, :12].view('<f4')).all():
                    self.flag('frame.matrix', f'{frames} frames')
        geos = first(chunks_in, 26)
        count = None
        if geos is not None:
            items = list(chunks(geos))
            count = sum(k == 15 for k, _, _ in items)
            header = first(items, 1)
            if header is not None and u32(header) != count:
                self.flag('geometry.count', f'{count} found, {u32(header)} expected')
            for n, (kind, item, _) in enumerate(items):
                if kind == 15:
                    self.geometry(item, n-1)
        for k, atomic, _ in chunks_in:
            if k == 20:
                sub = list(chunks(atomic))
                info = first(sub, 1)
                if info is None:
                    raise Invalid('atomic missing struct')
                fi = u32(info)
                if frames is not None and fi >= frames:
                    self.flag('atomic.frame', f'frame {fi} / {frames}')
                embedded = first(sub, 15)
                if embedded is not None:
                    self.geometry(embedded, 'inline')
                elif count is not None and len(info) >= 16 and u32(info, 4) >= count:
                    self.flag('atomic.geometry', f'geometry {u32(info, 4)} / {count}')

    def dictionary(self, b):
        parts = list(chunks(b))
        meta = first(parts, 1)
        actual = sum(k == 21 for k, _, _ in parts)
        if meta is not None and struct.unpack_from('<H', meta)[0] != actual:
            self.flag('texture.count', f'{actual} native textures')
        seen = set()
        for k, p, _ in parts:
            if k != 21:
                continue
            native = first(chunks(p), 1)
            if native is None:
                raise Invalid('native texture missing struct')
            platform = u32(native)
            if platform not in (8, 9):
                self.unsupported('texture platform %d' % platform)
                continue
            name = label(native[8:40])
            if not name:
                self.flag('texture.no_name', 'unnamed', 'review')
            if name in seen:
                self.flag('texture.duplicate', name, 'review')
            seen.add(name)
            self.tex[self.stem].add(name)
            self.stats['textures'] += 1
            raster, fmt, w, h, depth, levels, typ, flags = struct.unpack_from('<I4sHHBBBB', native, 72)
            if not w or not h or not levels or levels > max(w, h).bit_length():
                self.flag('texture.dimensions', f'{name} {w}x{h} mips {levels}')
                continue
            if w > 16384 or h > 16384:
                self.flag('texture.too_large', f'{name} {w}x{h}', 'review')
            if platform == 8:
                fmt = b'DXT' + bytes([48 + flags]) if flags <= 5 else b''
            if platform == 9 and flags & 2:
                self.unsupported('cubemap mip layout')
                continue
            pos = 88 + (1024 if raster & 0x2000 else 128 if raster & 0x4000 else 0)
            if levels == 1 and max(w, h) >= 512:
                self.stats['large_single_mip'] += 1
            short = []
            for i in range(levels):
                if pos + 4 > len(native):
                    self.flag('texture.mip_bounds', f'{name} level {i}/{levels}')
                    break
                n = u32(native, pos)
                pos += 4
                if n == 0 and i > 0 and len(native)-pos == (levels-i-1)*4 and not any(native[pos:]):
                    self.flag('texture.empty_tail', f'{name}, levels {i}..{levels-1}, starts at {w}x{h}', 'review')
                    break
                if not n or pos + n > len(native):
                    self.flag('texture.mip_bounds', f'{name} level {i}/{levels}, {n} bytes')
                    break
                need = mip_bytes(fmt, w, h)
                if need and n < need:
                    short.append(f'{i} {w}x{h} {n} < {need}')
                if not need and not raster & 0x6000 and depth in (8, 16, 24, 32):
                    if platform == 9 and int.from_bytes(fmt, 'little') in (20,21,22,23,24,25,26,28,50,51):
                        if n < w*h*depth//8:
                            self.flag('texture.row_size', f'{name} level {i} {w}x{h}, {n} bytes', 'review')
                self.stats['mips'] += 1
                pos += n
                w, h = max(1, w//2), max(1, h//2)

            if short:
                self.flag('texture.block_size', f'{name} {fmt.decode("ascii")}, {len(short)} mip(s), first {short[0]}')

    def collision(self, b):
        at = 0
        while at < len(b):
            if b[at:at+4] not in (b'COL2', b'COL3', b'COL4', b'COLL'):
                if at == 0 or any(b[at:]):
                    self.unsupported('nonstandard collision')
                break
            n = u32(b, at+4) + 8
            if n < 32:
                raise Invalid('COL model header')
            obj = bounded(b, at, n)
            at += n
            if obj[:4] == b'COLL':
                self.unsupported('legacy COLL payload')
                continue
            name = label(obj[8:30])
            ns, nb, nf, _, _, _, so, bo, _, vo, fo, _ = struct.unpack_from('<HHHBBIIIIIII', obj, 72)
            self.stats['collision_models'] += 1
            for off, width, count in [(so, 20, ns), (bo, 28, nb), (fo, 8, nf)]:
                if not count:
                    continue
                if not off:
                    self.flag('collision.offset', name)
                    continue
                data = vec(obj, off+4, width*count, 'u1').reshape(-1, width)
                mat = data[:, -2] if width == 8 else data[:, -4]
                lights = data[:, -1]
                rail = (mat == 178) & (lights > 0) & (lights < 16)
                self.stats['collision_primitives'] += count
                self.stats['rail_no_night'] += int(rail.sum())
                if rail.any():
                    self.flag('contact.rail', f'{name}, {int(rail.sum())} / {count}', 'review')
                if width == 8:
                    high = int(data[:, :6].copy().view('<u2').max())
                    if not vo or vo+4+(high+1)*6 > min(len(obj), fo+4):
                        self.flag('collision.vertex', f'{name}, max {high}', 'review')

    def ide(self, b):
        if b'\0' in b[:256]:
            self.unsupported('binary IDE')
            return
        group, accepted = '', False
        for line in bytes(b).decode('cp1251','replace').casefold().splitlines():
            line = line.partition('#')[0].strip()
            if not line:
                continue
            if ',' not in line and len(line.split()) == 1:
                group = line
                if group in ('txdp','objs','tobj','anim','cars','peds','weap','hier'):
                    accepted = True
                continue
            fields = [v.strip() for v in line.split(',')] if ',' in line else line.split()
            if group == 'txdp' and len(fields) >= 2:
                self.parents[fields[0]].add(fields[1])
            elif group in ('objs','tobj','anim','cars','peds','weap','hier') and len(fields) >= 3:
                self.models[fields[1]].add(fields[2])
        if not accepted:
            self.unsupported('IDE without recognized sections')

    def shader(self, b):
        if b'\0' in b[:128]:
            self.unsupported('binary effect')
            return
        src = re.sub(rb'/\*.*?\*/|//[^\n]*', b'', bytes(b), flags=re.S)
        regs = sorted({int(v) for v in re.findall(rb'\bregister\s*\(\s*s(\d+)\s*\)', src, re.I)})
        targets = sorted(set(v.decode('ascii') for v in re.findall(rb'\b(?:ps|vs)_\d_\d\b', src, re.I)))
        self.effects.append([self.path, ','.join(targets), ','.join(str(v) for v in regs)])
        if any(v >= 16 for v in regs):
            self.flag('effect.slot', str(regs), 'review')
        if any(8 <= v <= 15 for v in regs):
            self.stats['effects_upper_slots'] += 1

    def dds(self, b):
        if b[:4] != b'DDS ':
            self.unsupported('DDS header')
            return
        if len(b) < 128 or u32(b, 4) != 124:
            raise Invalid('DDS header')
        h, w, _, depth, levels = struct.unpack_from('<5I', b, 12)
        fmt = bytes(b[84:88])
        if not w or not h or levels > max(w, h).bit_length():
            self.flag('texture.dimensions', f'{w}x{h}, {levels} mips')
            return
        if not mip_bytes(fmt, w, h) or depth > 1 or u32(b, 112) & 0x200:
            self.unsupported('DDS non-BC, volume or cube')
            return
        total = sum(mip_bytes(fmt,max(1,w>>i),max(1,h>>i)) for i in range(max(levels,1)))
        if total > len(b)-128:
            self.flag('texture.block_size', f'DDS {len(b)-128} < {total}')

    def log(self, b):
        text = bytes(b).decode('utf-8','replace')
        for code, pattern in (
            ('shader_opcode', r'ShaderTranspile[^\r\n]*skipped unhandled op=0x\w+'),
            ('shader_compile', r'HLSL compile failed'),
            ('rtv_srv', r'RTV/SRV hazard'),
            ('texture_create', r'CreateTexture failed'),
            ('device_lost', r'DXGI_ERROR_DEVICE_(?:REMOVED|HUNG|RESET)'),
        ):
            n = len(re.findall(pattern, text))
            if n:
                self.flag('runtime.' + code, f'{n} lines', 'log')
        self.stats['stat_lines'] += text.count(' STAT L=')

    def inspect(self, path, b):
        self.path = path
        file = path.rsplit('::',1)[-1].rsplit('/',1)[-1]
        self.stem, _, ext = file.casefold().rpartition('.')
        self.stats['files_' + ext] += 1
        b = memoryview(b)
        try:
            if ext == 'ide':
                self.ide(b)
            elif ext in ('fx','hlsl'):
                self.shader(b)
            elif ext == 'log':
                self.log(b)
            elif ext == 'col':
                self.collision(b)
            elif ext == 'dds':
                self.dds(b)
            elif ext in ('dff', 'txd'):
                expected = 16 if ext == 'dff' else 22
                if len(b) < 12 or u32(b) != expected:
                    self.unsupported('unrecognized ' + ext)
                    return
                # IMG records are sector padded and can contain leftover bytes after the actual RW chunk.
                pos = 0
                while pos+12 <= len(b) and u32(b,pos) == expected:
                    end = pos + 12 + u32(b, pos+4)
                    if end == pos + 12:
                        raise Invalid('empty root')
                    if end > len(b):
                        raise Invalid(f'root ends at {end}, file {len(b)}')
                    block = b[pos+12:end]
                    if ext == 'dff':
                        self.clump(block)
                    else:
                        self.dictionary(block)
                    pos = end
        except (Invalid, struct.error, ValueError, OverflowError, IndexError) as e:
            self.flag('rw.size' if ext in ('dff', 'txd') else ext+'.size', str(e)[:120], 'coverage')
        else:
            if ('unsupported', self.path) not in self.partial:
                self.stats['read_' + ext] += 1

    def archive(self, path, b):
        self.path = path
        self.stats['archives'] += 1
        if len(b) < 8 or b[:4] != b'VER2':
            self.unsupported('non-VER2 IMG')
            return
        count = u32(b, 4)
        if count*32+8 > len(b):
            self.flag('img.bounds', 'directory')
            return
        self.stats['read_img'] += 1
        self.stats['img_entries'] += count
        for i in range(count):
            off, length, alternate, raw = struct.unpack_from('<IHH24s', b, 8+32*i)
            file = label(raw)
            start, n = off*2048, (alternate or length)*2048
            self.path = path + '::' + file
            if start < count*32+8 or start+n > len(b):
                self.flag('img.bounds', f'entry {i}, {start}+{n}/{len(b)}')
            elif file.endswith(('.dff','.txd','.col','.dds','.fx','.hlsl','.ide')):
                self.inspect(self.path, memoryview(b)[start:start+n])

    def walk(self, root):
        def denied(err):
            self.path = str(Path(err.filename).relative_to(root))
            self.flag('unreadable', type(err).__name__, 'coverage')
        for base, dirs, files in os.walk(root, onerror=denied):
            dirs[:] = sorted(d for d in dirs if not (Path(base)/d).is_symlink()
                             and not getattr(os.path, 'isjunction', lambda _: False)(Path(base)/d))
            for file in sorted(files):
                p = Path(base)/file
                ext = p.suffix.lower()
                if ext not in ('.img','.txd','.dff','.col','.dds','.fx','.hlsl','.ide') and file.lower()!='moderncore.log':
                    continue
                self.path = path = p.relative_to(root).as_posix()
                try:
                    if p.is_symlink() or not p.stat().st_size:
                        self.unsupported('empty or link')
                        continue
                    with p.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as b:
                        self.stats['bytes'] += len(b)
                        if ext == '.img':
                            self.archive(path, b)
                        else:
                            self.inspect(path, b)
                except (OSError, ValueError, OverflowError) as e:
                    self.path = path
                    self.flag('unreadable', type(e).__name__, 'coverage')
        self.finish()

    def finish(self):
        all_names = set().union(*self.tex.values())
        for path, model, texture in sorted(set(self.materials)):
            self.path = path
            banks = set(self.models.get(model, ()))
            if not banks:
                self.stats['refs_unmapped'] += 1
                continue
            todo = list(banks)
            while todo:
                for parent in self.parents.get(todo.pop(), ()):
                    if parent not in banks:
                        banks.add(parent)
                        todo.append(parent)
            if any(texture in self.tex.get(key, ()) for key in banks):
                self.stats['refs_resolved'] += 1
            elif texture in all_names:
                self.stats['refs_external'] += 1
            else:
                self.stats['refs_unresolved'] += 1
                self.flag('refs.unresolved', f'{texture} | {",".join(sorted(banks))}', 'review')

    def save(self, folder):
        folder.mkdir(parents=True, exist_ok=True)
        for name, header, rows in [('findings', ['class','check','asset','detail'], self.rows),
                                   ('effects',['file','profiles','samplers'], self.effects)]:
            with (folder / (name+'.csv')).open('w', encoding='utf-8-sig', newline='') as f:
                w = csv.writer(f, delimiter=';')
                w.writerow(header)
                for row in rows:
                    w.writerow("'" + v if v.lstrip().startswith(('=', '+', '-', '@')) else v for v in row)
        payload = dict(client=self.client, stats=self.stats, coverage=self.opaque,
                       counts=Counter(row[1] for row in self.rows), grades=Counter(row[0] for row in self.rows))
        (folder/'summary.json').write_text(json.dumps(payload, indent=2, ensure_ascii=False), 'utf8')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root', type=Path)
    cli.add_argument('--out', type=Path, required=True)
    cli.add_argument('--name', default='')
    args = cli.parse_args()
    if not args.root.is_dir() or args.out.resolve().is_relative_to(args.root.resolve()):
        cli.error('Select an existing game and an output folder outside the game')
    audit = Audit(args.name or args.root.name)
    audit.walk(args.root)
    audit.save(args.out)
    print(audit.client, dict(audit.stats), dict(Counter(r[0] for r in audit.rows)))


if __name__ == '__main__':
    main()
