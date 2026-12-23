# Theme packs

A pack is one matching look for songs, Bible verses, names and the timer.

- **Use one:** press **Theme packs** at the top of any Laycue panel, pick a picture, press **Use this pack**.
- **Get more:** **Get more packs** lists the ones published in this repository's `packs/` folder on the `main` branch.
- **Make one:** set your looks in the panels, then **Save my look…**. **Share…** writes a `.laycuepack` file to send to anyone.
- **Open one you were sent:** **Open a pack file…**.

## One-click colours, Randomize, and which parts change

The same strip is in **Bible → Looks**, **Songs → Looks**, **Names → Templates**, **Timer → Look** and the **Theme packs** window.

- **Colour dots** (blue, dark, red, gold, green, purple, teal, orange, pink, navy and silver) recolour the design you have. Shapes and typeface stay, and words are kept readable (contrast of at least 4.5 to 1 on bars Laycue colours).
- **Randomize** makes up a new look: colours, shapes, typeface and texture. Sizes, capitals and full screen stay as you set them.
- **Undo** goes back one step, to the look before the last change.
- **What changes:** tick Bible, Songs, Names, Timer. A panel always changes itself; the others only when ticked. In the Theme packs window all four start ticked. Ticks are not remembered after OBS closes.

The rules are `common/src/packs/colour-theme.*` and `titles/src/core/recolour.*`, both tested.

## Publishing a pack (Christmas, Easter, a conference)

1. Make it in Laycue, **Save my look…**, then **Share…**.
2. Put the `.laycuepack` file in `packs/` and run `python3 packs/build-index.py`.
3. Commit both to `main`. Everyone sees it the next time they press **Get more packs**; no new version of Laycue is needed.

Only use pictures and fonts you have the right to share.
