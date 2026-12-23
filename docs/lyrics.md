# Laycue Lyrics

A small panel that puts song words on screen, two lines at a time.

## Using it

1. Open it: **Laycue → Lyrics**.
2. Type part of the song's name ("amaz", "well"). Matching songs appear; press **Enter** for the first or tap one.
   A song can also be found by its first line.
3. The song opens as a list of two-line slides, grouped by part (Verse 1, Chorus...). **Show on screen** puts the
   first slide up; **▶** / **◀** (or ↓ / ↑) move through it; tap any slide to jump.
4. **Hide** fades the words out. The first time you show a song, a "Laycue Lyrics" layer is added to the live scene.

Hotkeys (OBS Settings → Hotkeys): show or hide, next lines, previous lines.

## Songs

- **New song**: type or paste the words. A blank line starts a new part; a line such as `Verse 1`, `Chorus`,
  `Bridge` or `[Chorus]` names it.
- **Edit**: change the open song (or delete it).
- **Import…**: OpenLyrics `.xml` files (what OpenLP and other church software export) and plain `.txt` files. Several
  at once is fine.

15 public-domain hymns are included (Amazing Grace, Holy Holy Holy, It Is Well with My Soul, Blessed Assurance and
more). Your library is kept in `songs.json` in OBS's plugin config folder.

## Searching online

Type a song's name (adding the singer helps: "Excess Love Mercy Chinwo"). If it isn't in your songs, **Enter** (or
**Search online for "..."**) asks LRCLIB (https://lrclib.net) and lyrics.ovh, two free lyrics sites. It asks in several
ways at once: as typed, without words like "lyrics" and "live", and by title and singer when you type "Way Maker by
Sinach". If nothing comes back it tries shorter forms, in case a word is spelled wrong. The closest match is listed
first, and the same words only once. Tap a result and it is added to your songs and opened. After that it works without
the internet.

When a song is listed without its words, Laycue tries more spellings on both sites before saying so, and only takes the
words of a song with the same title.

### A song the free sites don't have

1. Under the results, press **Find the words on the web** (or **Genius**, **Musixmatch**, **AZLyrics**). Your browser
   opens on the song.
2. Select the words on the page and copy them (Ctrl+C).
3. They open in Laycue by themselves as a new song, without the page's extras (adverts, chords, "You might also like").
   Check them and save.

Laycue looks at the clipboard only after you press one of those buttons, for ten minutes at most, and only takes
something that looks like a song. **Paste words** does it by hand.

Laycue does not take words from those sites by itself: they don't allow it, they block programs that try, and the words
are licensed.

- Laycue only asks the two free sites when you search; nothing else is sent. It needs a secure (https) connection; OBS on Windows
  uses Windows' own web client for that.
- The words there are typed in by the community. Check them (**Edit**) before the service.
- The site has no licence for the words. The owner chose this source knowing that; churches should project songs
  under their own licence (CCLI in most countries), as the panel says under the results.

Code: `core/online.*` (the address, turning an answer into a song, choosing useful results; tested) and
`store/online-search.*` (the request, through the pack's web client `plugins/common/src/net`).

## Templates and how they look

Lyrics has seventeen templates in four packs (the same themes as Scripture's). **Classic**: **Black**, **White** (a solid
band), **Faded** (see-through), **No background** (the words alone, outlined so they read over video) and **Faded box**
(a see-through dark box, no edge line). Broadcast lyric looks: **White bars** and **Subtitles** (Modern: every line on
a bar of its own, in wide capitals), **Neon** (Worship: a slim purple band with glowing swooshes) and **Golden**
(Worship: a golden band with soft bokeh and laurel branches). **Modern**:
**Rule** and **Clean**. **Sanctuary**: **Night** and **Parchment**. **Worship**: **Notes**, **Equaliser** and **Record**
(a moving music picture beside the words) and **Aurora** (moving colours). **Edit this look** changes any of them, as in
Scripture: where on screen, what is behind the words (none, colour, faded, gradient, picture), the colours, the text
size, the text alignment, the font and whether songs **Fade** or **Cut** between slides. Two things only songs have:

- **Letters**: as written, **ALL CAPS**, or **First letter** (a capital at the start of every line).
- **Use the Scripture background**: copies the background of the Scripture template in use, so songs and verses
  match.

Code: `plugins/lyrics/src/core/song.*` (parts, slides, search, OpenLyrics, tested in `tests/test-lyrics.cpp`),
`store/` (library), `ui/` (the panel).

## The quick strip

Above **Show on screen**: **Lines on each slide** (1 to 6, saved with the song; a song file can say `Lines: 3` at the
top, and the song page has the same choice), **Mode** (**Full** screen or **Lower third**) and **Background** (**On**,
**Off**, and its colour). They change the look in use at once, without opening the look editor. The panel's top part
(song box, your songs, the song's lines, the strip, Show / Hide) fits in one view; drag the bar under it for more room.
