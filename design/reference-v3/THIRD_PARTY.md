# Third-party assets

## Chess silhouettes

SVG piece artwork by **Colin M. L. Burnett**, extracted from the installed `python-chess` / `chess.svg` module, without changing its path geometry. Repeated SVG IDs were removed for embedding. The python-chess documentation identifies the piece images as triple licensed under GFDL, BSD and GPL:

- https://python-chess.readthedocs.io/en/stable/svg.html
- https://github.com/niklasf/python-chess/blob/master/chess/svg.py

Extraction tool: `python-chess 1.999` / `chess 1.11.2`, by Niklas Fiekas and contributors. Its distributed GPL-3 text is retained in `licenses/python-chess-GPL-3.txt`. The actual editable vector paths are included in `assets.js`; no chess library is loaded at runtime.

## Font

DejaVu Sans Condensed, subset and converted to WOFF2 for this artifact. DejaVu changes are public domain; underlying Bitstream Vera copyright and permission notice are retained in `licenses/DejaVu.txt` and embedded in the standalone HTML. No font named Bitstream or Vera is redistributed.

https://dejavu-fonts.github.io/

## Tools (build/test only)

CairoSVG, Pillow, fonttools, Brotli and python-chess render and verify files locally; jsdom executes the HTML in tests. These packages are not loaded by the standalone prototype. Exact direct Python dependencies are in `requirements.txt`; jsdom is locked in `test-tools/package-lock.json`.
