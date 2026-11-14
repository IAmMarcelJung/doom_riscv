# Engine overlay

`engine/*.c` replace the `doom_riscv/src` files of the same name (the Makefile filters them out of
`SRCS_ENGINE`); the submodule stays untouched. `diff -u doom_riscv/src/<f> engine/<f>` shows the changes.

## Reduced-pixel rendering

`I_FinishUpdate` shows only every 2nd column and 100 (letterbox) or 120 (fullscreen) of the 200 rows
of `screens[0]`. The renderer now draws just those pixels:

- **Columns**: Doom's low detail (`detailLevel = 1`, set in `I_InitGraphics`): 160 columns, column x
  written only to screen column 2x (the shown one), no doubling. Low-detail fuzz and translated
  drawers added (`R_DrawFuzzColumn`/`R_DrawTranslatedColumn` dispatch on `detailshift`, since
  `r_things.c` calls the latter directly).
- **Rows**: `r_rows.h` holds the shown-row set (Doom row `k * 200 / DISPLAY_ROWS`) and the step
  pattern (letterbox: every 2nd row; fullscreen: steps 1,2,2). Column drawers walk only shown rows
  (texture coordinate stepped by the same amount, so shown pixels are exact); `R_MapPlane` skips
  hidden rows; fuzz reads the shown rows above/below. `I_ReadScreen` (wipe start/end) fills hidden
  view rows from the nearest drawn row, as the melt shifts rows.

Knobs: `make RENDER_DETAIL=high` (stock 320-column drawers), `make RENDER_ROWS=all` (every row).

## Frame check

`tools/frames_diff.py` compares two builds at equal game tics (rvsim `-K gametic`; Doom runs a
fixed 5 tics per frame at these speeds, so nearly all frames line up):

```sh
python3 tools/frames_diff.py run doom-full.bin doom.elf runs/a          # hashes + s/frame
python3 tools/frames_diff.py keys runs/a/hashes.txt runs/b/hashes.txt -o keys.txt --max 40
python3 tools/frames_diff.py run doom-full.bin doom.elf runs/a --keys keys.txt   # key_<tic>.ppm
python3 tools/frames_diff.py diff runs/a runs/b --keys keys.txt --out runs/diff  # A | B | diff
```
