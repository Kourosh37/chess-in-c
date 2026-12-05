The original Staunton, Studio and Medallion sets contain twelve 384 × 384
RGBA textures each. Qt Quick uses the selected set for both board
orientations, move animations, player labels and captured pieces.
Legacy restores the twelve 150 × 150 PNGs from commit 115285e.
Run python3 tools/render_piece_sets.py to regenerate Studio and Medallion.
