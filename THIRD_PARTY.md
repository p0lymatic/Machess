# Third-party notices

Machess application, authored alternative piece shapes/motion and Cairo result/review
badges: MIT, see LICENSE. Result/review vectors and the approximate move-quality
heuristic are original; no proprietary review assets or classification algorithm
are included. Stockfish is an external optional UCI executable, not bundled or
linked into Machess; its own license/distribution remains separate.

`data/pieces/classic-*.svg` reproduces the geometry of Colin M. L. Burnett's
chess pieces, extracted from the approved `design/reference-v3/assets.js`.
The BSD licensing option is selected. IDs removed, SVG wrapper added;
geometry unchanged. No python-chess runtime or rules code is included.

Sources and licensing confirmation:
- https://python-chess.readthedocs.io/en/stable/svg.html
- https://commons.wikimedia.org/wiki/File:Chess_plt45.svg
- https://github.com/niklasf/python-chess/blob/master/chess/svg.py

Copyright (c) Colin M. L. Burnett. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.
3. Neither the name of the author nor the names of its contributors may be used
   to endorse or promote products derived from this software without specific
   prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS "AS IS" AND ANY EXPRESS
OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER
IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY
OF SUCH DAMAGE.

The approved HTML prototype retains its own font and historical asset notices
in `design/reference-v3/THIRD_PARTY.md` and `design/reference-v3/licenses/`.
Machess uses the system's fonts and dynamically links GTK2, GLib, Cairo,
JSON-GLib, libcurl, librsvg and optional Hildon under their respective licenses.
