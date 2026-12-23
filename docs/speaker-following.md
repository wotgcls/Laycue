# The camera that follows the speaker

In a split screen the camera only gets a slice of the picture. When the speaker walks, they leave the slice. Laycue moves the slice with
them, so nobody has to drag a crop while the service runs.

## Use it

1. **Laycue Scenes → Layouts → New layout → Speaker and slides.**
2. Check the camera and the slides layer (both are filled in for you), and leave **Keep the speaker in the middle** on.
3. Press **Make this layout**. The new shot is in **Shots**. Tap it and press **Go Live**: following starts by itself.
4. To hold the picture still for a moment, use the switch under the live picture, or the hotkey **Laycue: Follow the speaker, or hold still**.

It works in any layout where the camera's part is narrower than the camera picture.

## What it can and cannot do

| | |
|---|---|
| Works best | A wide, fixed camera: speaker standing, light on them, a calm background |
| Moves | Left and right, inside the picture the camera already gives. It never drives a PTZ camera's motors |
| Follows | One person. Someone else walking close past the speaker can pull it over |
| Standing still | It stays where the speaker was last seen |
| Picture quality | A third of a 1080p picture is enlarged a little when shown full height; a 4K camera gives more room |
| Off | Outside such a layout nothing is watched and nothing is computed |

Faces help it on Windows, where Windows' own face finder is used. Elsewhere it follows movement and the speaker's look only.
Everything happens on the computer; no picture leaves it.

## Checked so far

With a made-up walking speaker in OBS on Linux: never lost in a full walk, on average 8 to 10% of the slice away from the middle. Not yet
checked with a real camera, nor the Windows face finder in use.

## For developers

`core/subject-track.*` (tested) decides where the person is and how the frame glides; `obs/subject-camera.*` looks at a 640×360 copy
about eight times a second on its own thread and moves only the crop of the camera item in Laycue's own layout scene (and the copy on the
air in Studio Mode); `features/auto-follow.*` switches it on only while such a layout is live or in Preview.
