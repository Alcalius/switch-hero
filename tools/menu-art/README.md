# Menu art

The pre-drawn main menu layers in `assets/menu/` are rendered from these scripts
tonearm, logo and the two backdrops) are rendered from these scripts with
Playwright and Chromium: `python3 gen_menu_assets.py`, then crop as in the
commit that added them. The turntable is drawn flat and tilted with a CSS 3D
transform; `look::deck::project()` in `src/look.cpp` is the same transform, so
the record and tonearm, drawn flat in the game, land on the tilted body.

Since 0.5.0 the turntable is isometric: `gen_iso.py` renders the body (with
its side faces, feet and platter rim drawn in screen space), the sheen and
the cap; the record and tonearm come from `gen_menu_assets.py`.
