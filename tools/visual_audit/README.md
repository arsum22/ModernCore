# Offline visual audit

Inspect a GTA SA client without loading its code. Scan each installation separately. The tool reads loose files and standard VER2 IMG entries using read-only file mappings. It does not attach to the game, decompress proprietary packs or modify client assets. Use a stable copy while the launcher is idle.

Requires Python 3.10+ and NumPy. From the repository root, run

```powershell
python -m pip install numpy
python -B -m unittest discover -s tools/visual_audit
python -B tools/visual_audit/visual_audit.py C:/Games/Example --name Example --out C:/Reports/Example
```

Use a fresh output directory outside the client for each run. Reusing a directory replaces the three report files. The plugin and its build have no Python or NumPy dependency.

## What to check

* `summary.json` records counts and coverage. Compare `read_dff` with `files_dff`, `read_txd` with `files_txd`, and `read_img` with `archives`. A missing counter means zero. Bytes count the sizes of mapped files, including padding and unreadable archive payloads. Texture and geometry counters can include records decoded before a partial read.
* `findings.csv` contains class, check, relative path and detail. An archive entry uses `pack.img::file.dff`. A row represents one observation. Several observations may come from one model. A clean result on unsupported files says nothing about their contents.
* `effects.csv` lists explicit sampler slots and profiles in loose shader source. It does not expand includes, compile effects or inspect runtime bytecode.

Both CSV files use UTF-8 with a BOM and semicolon delimiters. No raw log lines are exported. Check paths before sharing.

| Class | Interpretation |
| --- | --- |
| invalid | A structural or numerical inconsistency, such as a referenced non-finite UV, an invalid index or a short compressed mip. Verify the active asset and its actual draw call. |
| review | A heuristic, such as an authored sphere smaller than the vertex extent, all-black night colors, zero terminal mips or an unresolved texture. Client overrides, deliberate effects and streaming can explain these. |
| coverage | Opaque, unreadable, partial or nonstandard data. No assumption of correctness or corruption. |
| log | A diagnostic string in the local ModernCore.log. Check its build and time against the affected scene. |

The parser examines RenderWare clumps, frames, indexed geometry, mesh plugins, materials, skin weights, prelighting, native PC texture dictionaries, compressed 2D DDS files and selected collision fields. Non-finite positions, normals and texture coordinates are checked against both triangle and BinMesh indices. References are approximate and limited to IDE declarations and TXDP parents in the same client. A matching name does not resolve load order. Custom files, other platforms, legacy collision payloads, cubemaps and non-VER2 archives have limited or no coverage.

## Reproducing a symptom

Confirm a referenced finding in the active client using matching scene, weather, camera and graphics settings. Compare a baseline without the plugin, a release and the candidate Nightly. Capture successive simulation and replay frames for flicker, motion, HUD depth, shadows and particles. Record frame times and accepted presents separately. Static observations cannot establish a visible regression, crash cause or FPS effect.

For engine-side checks run `check.bat` from the repository root. The shader reflection, WARP and camera tests complement this scanner. They cannot guarantee equality of every modpack scene.
