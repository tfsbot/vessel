# Case renders

Makes the pictures in [`../../in-case/`](../../in-case/): each Vessel panel in a two-row Eurorack case, using the panel's real STL from `stl/`. The other modules, the case and the cables are generated stand-ins, not real products.

You need [Blender](https://www.blender.org/) 4.2 or later. Cycles renders on the GPU if it finds one (OptiX or CUDA), otherwise on the CPU.

```
blender -b -P scene.py -- CONFIG OUT.jpg [SAMPLES] [SHOT]
```

- `CONFIG`: `portrait` or `landscape` (5-inch Touch Display 2), or `orig7` (original 7-inch display).
- `SAMPLES`: render samples, default 128. The pictures in the repo use 256.
- `SHOT`: `hero` (close up, shallow focus) or `wide` (the whole case).

For example, the six pictures:

```
for c in portrait landscape orig7; do
  for s in hero wide; do blender -b -P scene.py -- $c ../../in-case/case-$c-$s.jpg 256 $s; done
done
```

The screen pictures in `ui/` are the real Touch Panel page (`rackbridge/vcv-receiver/res/touch.html`) with a sample layout, screenshotted at each screen's size by `make_ui.py` with headless Chrome. Run it again after changing the page.
