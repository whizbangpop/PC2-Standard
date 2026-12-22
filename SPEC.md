# PC2: Predictable Closed Captions

Version 1.0, draft 1 (22 December 2026)

Copyright 2026 whizbangpop. Licensed under [CC BY 4.0](LICENSE-CC-BY-4.0).

## 1. Introduction

### 1.1 Purpose

PC2 is a subtitle format built so that the same file looks the same everywhere. Who is speaking, what colour they are and where their words appear are all decided by rules in this document, not by each player.

A PC2 subtitle exists in two forms:

| Form | Extension | Purpose |
| --- | --- | --- |
| Source file | `.pc2` | Plain text. Written and read by people and by subtitling software. |
| Compiled file | `.pc2c` | Binary. Produced from a source file by a compiler and decoded by media players during playback. |

All decisions about colour, line breaks and position are made once, by the compiler. The compiled file carries the results, so a player only has to draw them.

### 1.2 Goals

1. A character keeps the same colour wherever possible.
2. Any change of colour ends with the scene.
3. Subtitles can appear at the same time, but never overlap on screen.
4. Two conforming compilers given the same source produce the same result.
5. A person can write a source file in a text editor.

### 1.3 Key words

The key words MUST, MUST NOT, SHOULD, SHOULD NOT and MAY are to be interpreted as described in BCP 14 (RFC 2119 and RFC 8174) when, and only when, they appear in capitals.

### 1.4 Terms

- **Subtitle**: one piece of text shown for one period of time. Each subtitle is one line of the source file.
- **Speaker**: the name given in a subtitle's character field.
- **Key character**: a speaker declared in the metadata section.
- **Unlisted character**: a speaker that is not declared, such as "Porter 1".
- **Scene**: a group of consecutive subtitles. Temporary colours last until the end of the scene.
- **Region**: a named area of the picture in which subtitles are placed.
- **Box**: the exact rectangle reserved for one subtitle.
- **Picture**: the video frame, excluding any bars added by the player.

### 1.5 Conformance

- A **conforming source file** produces no errors under this specification. It may produce warnings.
- A **conforming compiler** accepts every conforming source file, reports every diagnostic in section 11 that applies, and writes the compiled file defined in section 9. It MUST NOT write a compiled file if there is any error.
- A **conforming player** decodes compiled files as defined in section 9 and draws them as defined in section 10.

Subtitle editors that save source files SHOULD run the same checks as a compiler and show the results to the author.

## 2. A complete example

```pc2
PC2 1.0

[metadata]
title: The Harbour Light
language: en-GB

character Mara
  colour: yellow
  actor: Example Actor

character Tobias
  colour: cyan

[subtitles]

scene The pier, dawn
00:00:04.000 --> 00:00:06.000 | @sfx   | top          | gulls crying
00:00:05.000 --> 00:00:07.200 | Tobias | bottom       | You came back.
00:00:10.400 --> 00:00:13.400 | Tobias | bottom-left  | You could have written!
00:00:11.200 --> 00:00:14.000 | Mara   | bottom-right | I did write!
```

## 3. Source file structure

### 3.1 Encoding and lines

- A source file MUST be UTF-8. A byte order mark is allowed and ignored.
- Lines end with LF or CRLF.
- The compiler MUST convert the text to Unicode Normalisation Form C before doing anything else.
- Control characters other than tab, and the separators U+2028 and U+2029, are not allowed.
- A line MUST NOT exceed 65,535 bytes of UTF-8.
- "Space" in this document means U+0020 only. A no-break space is ordinary text, so it can be used to keep two words together.
- Blank lines are ignored.
- A line whose first non-blank character is `#` is a comment and is ignored. A `#` anywhere else is ordinary text.
- Names and keys are case-sensitive.

### 3.2 Order

A source file consists of, in this order:

1. The header line `PC2 1.0`, which MUST be the first line.
2. The line `[metadata]`, followed by the metadata section.
3. The line `[subtitles]`, followed by the subtitle section.

Each section MUST appear exactly once. A compiler MUST reject a major version it does not support. It SHOULD accept a higher minor version and treat what it does not recognise as section 11 requires.

## 4. Metadata section

### 4.1 File details

Details about the whole file are written as `key: value`, one per line, without indentation.

| Key | Required | Value |
| --- | --- | --- |
| `language` | Yes | BCP 47 language tag, such as `en-GB` |
| `aspect` | No | Picture shape as `W:H`, from `1:4` to `4:1`. Default `16:9` |
| `palette` | No | Comma-separated colours for automatic assignment. Default in 4.4 |
| `title` | No | Text |
| `description` | No | Text |
| `season`, `episode` | No | Text |
| `imdb` | No | IMDb title identifier |
| `author` | No | Who wrote the subtitles |
| `created` | No | Date, preferably `YYYY-MM-DD` |

### 4.2 Characters

A key character is declared by `character` and a name, followed by indented `key: value` lines.

```
character Captain Vance
  colour: white
  actor: Example Actor
```

| Key | Required | Value |
| --- | --- | --- |
| `colour` | Yes | The character's preferred colour (4.4) |
| `actor` | No | Text |
| `description` | No | Text |
| `imdb` | No | IMDb name or character identifier |

A name MAY contain spaces. It MUST NOT be empty, contain `|` or start with `@`, and MUST be unique.

The colour is a preference. The character has it in every scene unless section 8 assigns a temporary one.

### 4.3 Custom details

Any other detail MAY be added to the file, a character or a region using a key that starts with `x-`, such as `x-production-code: HL-101`. Compilers MUST accept these without a warning. Those belonging to the file or a character are carried into the compiled file.

An unknown key that does not start with `x-` is ignored, with warning W001.

A key MUST NOT be repeated in the same place, and its value MUST NOT be empty.

### 4.4 Colours

A colour is `#RRGGBB` (sRGB) or one of these names. The list is also the default palette, in this order.

| Order | Name | Value |
| --- | --- | --- |
| 1 | `white` | `#FFFFFF` |
| 2 | `yellow` | `#FFFF00` |
| 3 | `cyan` | `#00FFFF` |
| 4 | `green` | `#00FF00` |
| 5 | `orange` | `#FFA500` |
| 6 | `pink` | `#FF9ECF` |
| 7 | `blue` | `#8AB8FF` |
| 8 | `lavender` | `#C8A2FF` |

`#C0C0C0` is the **sound colour**, used for sound effects and music (6.4).

A palette MUST NOT repeat a colour. Any colour whose WCAG 2 contrast ratio against black is below 4.5:1 gives warning W204.

The spelling `color` is accepted wherever `colour` is a key or keyword.

## 5. Regions

### 5.1 Coordinates

Positions and sizes are percentages of the picture's width or height, with up to two decimal places. The origin is the top left corner. Compilers MUST store them as whole numbers of hundredths of a percent, called **units**, so 100% is 10,000 units. All layout arithmetic is done in units with integers.

The **safe area** is the picture without a 5% margin on each edge.

### 5.2 Default regions

Every file has these eight regions. They do not need to be declared.

| Name | x | y | Width | Height | Align | Anchor |
| --- | --- | --- | --- | --- | --- | --- |
| `top-left` | 5% | 5% | 40% | 20% | left | top |
| `top` | 15% | 5% | 70% | 20% | centre | top |
| `top-right` | 55% | 5% | 40% | 20% | right | top |
| `left` | 5% | 30% | 40% | 40% | left | middle |
| `right` | 55% | 30% | 40% | 40% | right | middle |
| `bottom-left` | 5% | 75% | 40% | 20% | left | bottom |
| `bottom` | 15% | 75% | 70% | 20% | centre | bottom |
| `bottom-right` | 55% | 75% | 40% | 20% | right | bottom |

`top` and `bottom` are wide enough for a full line of dialogue, so they share some space with the corners beside them. This is safe, because the overlap rule (7.4) applies to the subtitles, not to the regions.

### 5.3 Custom regions

A custom region is declared in the metadata section by `region` and a name, followed by indented lines.

```
region shop-sign
  x: 30%
  y: 40%
  width: 40%
  height: 12.5%
  align: centre
  anchor: middle
```

| Key | Required | Value |
| --- | --- | --- |
| `x`, `y`, `width`, `height` | Yes | Percentage |
| `align` | No | `left`, `centre` (or `center`) or `right`. Default `centre` |
| `anchor` | No | `top`, `middle` or `bottom`. Default `bottom` |
| `description` | No | Text |

A region name starts with a letter from `a` to `z` and contains only `a` to `z`, `0` to `9` and `-`. Names MUST be unique. A file can have up to 255 regions, including the default ones.

### 5.4 Region checks

A compiler MUST make these checks:

1. **Default name.** If a custom region uses the name of a default region, report W101 and ignore the custom definition. The default region stays as defined in 5.2.
2. **Outside the picture, or too small.** If any part is outside the picture, or the region cannot hold one line of two cells (7.1), report E105.
3. **Outside the safe area.** Report W103.
4. **Same area as a default.** For each default region, find the area shared with the custom region. If it is at least half the area of the smaller of the two, report W102 and name the default region, so the author can decide whether the custom one is needed. The custom region remains usable.

## 6. Subtitle section

### 6.1 Scenes

A scene starts with the word `scene`, optionally followed by a name. All subtitles MUST belong to a scene.

A scene lasts from its earliest start to its latest stop. A scene MUST NOT start before the previous scene has finished (E102). If speech carries on across a cut, end the subtitle at the cut and continue it in the next scene, or keep it in one scene only.

A scene without subtitles is dropped, with warning W305.

### 6.2 Subtitles

Each subtitle is one line with four fields separated by `|`:

```
START --> STOP | CHARACTER | REGION | TEXT
```

- **START** and **STOP** are `HH:MM:SS.mmm`, measured from the start of the video. Hours have two or three digits. STOP MUST be later than START.
- **CHARACTER** is a key character, any other name, or a sound name (6.4).
- **REGION** is a default or custom region.
- **TEXT** is the rest of the line, so it MAY contain `|`.

Spaces and tabs around each field are ignored, so columns can be lined up. All four fields are required.

A subtitle is visible at time *t* when START ≤ *t* < STOP. One that stops at the moment another starts is therefore not on screen with it.

Subtitles SHOULD be written in order of START. If one is not, the compiler reports W304 and sorts them. Subtitles with the same START keep their order in the file.

### 6.3 Text

- `\n` starts a new line on screen.
- `\\` is a backslash.
- Any other use of a backslash is an error.
- Runs of spaces and tabs become one space, and those at the start and end of each line are removed.
- Text and each line within it MUST NOT be empty.
- There is no markup. All other characters are shown as written.

### 6.4 Sounds

Two names starting with `@` are reserved for sounds:

| Name | Use | Shown as |
| --- | --- | --- |
| `@sfx` | Sound effects | `[text]` |
| `@music` | Music | `♪ text ♪` |

The compiler adds the brackets or notes unless the text already starts and ends with them. Sounds always use the sound colour and take no part in section 8. Other names starting with `@` are reserved and are an error.

### 6.5 Choosing a temporary colour

An author can give any speaker a colour for one scene by writing this after the `scene` line and before the first subtitle:

```
colour Iris: green
```

The colour applies to that scene only and gives no W201 warning.

## 7. Layout

To check for overlap without knowing which font a player has, PC2 gives every character a fixed amount of room. Players then have to fit their text into it (10.2).

### 7.1 Metrics

For an aspect of *W*:*H*, with *S* the smaller of *W* and *H*:

- line height = ceil(540 × *S* / *H*) units of picture height
- cell width = ceil(270 × *S* / *W*) units of picture width

At 16:9 these are 540 and 152. The number of cells per line in a region is floor(region width / cell width) − 1. At 16:9 that is 45 for `top` and `bottom` and 25 for the other default regions.

### 7.2 Width of text

The width of text is the sum of its code points' widths:

- 0 cells for general categories Mn, Me and Cf
- 2 cells for East Asian Width W or F
- 1 cell for everything else

A compiler SHOULD document which version of the Unicode Character Database it uses.

### 7.3 Line breaking

Each line written by the author is wrapped separately. Words are separated by spaces. Add words to the line while it stays within the region's cells per line, then start a new one.

A word that is too wide by itself starts on a new line and is split between code points, with as many as possible on each line. The rest of the word is then treated as an ordinary word at the start of the next line. This gives W303.

### 7.4 Overlap rule

**The boxes of two subtitles that are visible at the same time MUST NOT intersect.** Boxes that only touch along an edge do not intersect. This applies across all regions.

A box's width is (cells in its longest line + 1) × cell width. Its height is lines × line height.

### 7.5 Placement

Within each scene, place subtitles in order of START, then file order. Once placed, a subtitle never moves.

To try a subtitle in a region:

1. Wrap the text for the region. If the box is wider or taller than the region, it does not fit.
2. Set the horizontal position from `align`: against the left edge, against the right edge, or at x + floor((region width − box width) / 2).
3. Set the vertical position from `anchor`: against the top edge, against the bottom edge, or at y + floor((region height − box height) / 2).
4. Look for a subtitle already placed in this scene that is visible at this one's START and whose box intersects this box. Take the earliest placed. If there is none, the subtitle fits here.
5. Otherwise move the box clear of it: directly above if the anchor is `bottom`, directly below if it is `top` or `middle`. If the box is no longer fully inside the region, it does not fit. Otherwise repeat from step 4.

Try the region the author asked for first, then each of these that was not already tried, in this order: `bottom`, `top`, `bottom-left`, `bottom-right`, `top-left`, `top-right`, `left`, `right`.

Report the outcome as follows:

| Outcome | Report |
| --- | --- |
| Fits in the requested region | Nothing |
| Fits after moving clear of subtitles in the same region only | Nothing. This is normal stacking |
| Fits after moving clear of a subtitle in a different region | W301 |
| Fits only in another region | W302 |
| Fits nowhere | E104. The file cannot be compiled |

## 8. Colour assignment

At the start of each scene, forget every assignment from the previous scene, then apply any set by the author (6.5).

Go through the scene's subtitles in order of START, then file order. When a speaker appears for the first time in the scene and has no colour yet:

1. **Preferred colour.** If the speaker is a key character and no one else in this scene has their colour, assign it.
2. **Unclaimed colour.** Otherwise, assign the first palette colour that is not in use in this scene and is not the preferred colour of any key character.
3. **Borrowed colour.** Otherwise, assign the first palette colour that is not in use in this scene.
4. **Shared colour.** Otherwise, assign the palette colour whose latest subtitle in this scene is the longest ago. A colour with no subtitle yet counts as the longest ago, and ties go to palette order. Report W202.

If a key character is given a colour by steps 2 to 4, also report W201. The speaker keeps the assigned colour until the scene ends.

The procedure never looks ahead. An unlisted character can therefore borrow a key character's colour before that character speaks (step 3), in which case the key character has a temporary colour until the next scene. Step 2 makes this happen only when the palette has run out of unclaimed colours.

`examples/03-temporary-colours.pc2` shows this:

| Speaker, in order | Colour | Reason |
| --- | --- | --- |
| Porter 1 | cyan | Step 2 |
| Porter 2 | green | Step 2 |
| Porter 3 | white | Step 3: borrows Captain Vance's colour |
| Captain Vance | yellow | Step 3, with W201: white is in use |
| Captain Vance, next scene | white | Step 1 |

## 9. Compiled format

### 9.1 Data types

All numbers are unsigned and little-endian.

| Type | Meaning |
| --- | --- |
| `u8`, `u16`, `u32`, `u64` | Integer of that many bits |
| `rgb` | Three `u8`: red, green, blue |
| `str` | `u16` length in bytes, then that many bytes of UTF-8 |
| `props` | `u16` count, then that many pairs of `str` key and `str` value |

Times are `u32` milliseconds. Positions are `u16` units (5.1).

### 9.2 File layout

| Bytes | Content |
| --- | --- |
| 8 | Signature `89 50 43 32 0D 0A 1A 0A` |
| 1 | `u8` major version, 1 |
| 1 | `u8` minor version, 0 |
| 2 | `u16` reserved. Write 0, ignore when reading |
| Rest | Chunks |

Each chunk is:

| Field | Type |
| --- | --- |
| Type | 4 ASCII bytes |
| Length of payload | `u32` |
| Payload | |
| Checksum | `u32` CRC-32 (as in zlib and PNG) of type and payload |

Chunks MUST appear in this order: `HEAD`, `META`, `CHAR`, `REGN`, `INDX`, one `SCNE` for each scene in time order, `ENDC`. Only `SCNE` can be repeated or absent.

Later minor versions MAY add chunk types and MAY add fields to the end of existing payloads. Decoders MUST skip chunk types they do not know and ignore extra bytes at the end of a payload. Decoders MUST reject an unknown major version.

### 9.3 HEAD

| Field | Type |
| --- | --- |
| Aspect width, aspect height | `u16`, `u16` |
| Duration: end of the last scene, or 0 | `u32` |
| Number of scenes | `u32` |
| Total number of subtitles | `u32` |
| Language | `str` |

### 9.4 META

One `props` holding the file details, in source order. Keys ignored under W001 are left out.

### 9.5 CHAR

A `u16` count, then for each character:

| Field | Type |
| --- | --- |
| Flags. Bit 0 is set for a key character. Other bits are 0 | `u8` |
| Preferred colour, or zeros if not a key character | `rgb` |
| Name | `str` |
| Other details, without the colour | `props` |

Key characters come first, in order of declaration, then unlisted characters in order of first appearance. There can be at most 65,535.

### 9.6 REGN

A `u8` count, then for each region:

| Field | Type |
| --- | --- |
| Flags. Bit 0 is set for a default region. Other bits are 0 | `u8` |
| x, y, width, height | 4 × `u16` |
| Align: 0 left, 1 centre, 2 right | `u8` |
| Anchor: 0 top, 1 middle, 2 bottom | `u8` |
| Name | `str` |

Default regions come first, in the order of 5.2, then custom regions in order of declaration. Regions are included for information. Players do not need them to draw subtitles.

### 9.7 INDX

A `u32` count, then for each scene:

| Field | Type |
| --- | --- |
| Position of the scene's `SCNE` chunk, in bytes from the start of the file | `u64` |
| Scene start | `u32` |
| Scene end | `u32` |

### 9.8 SCNE

| Field | Type |
| --- | --- |
| Scene number, from 0 | `u32` |
| Start, end | `u32`, `u32` |
| Name, which may be empty | `str` |
| Number of subtitles | `u32` |
| Subtitles, in placement order (7.5) | |

Each subtitle is:

| Field | Type |
| --- | --- |
| Start, stop | `u32`, `u32` |
| Position in the `CHAR` list, or 65535 for a sound | `u16` |
| Kind: 0 speech, 1 sound effect, 2 music | `u8` |
| Position in the `REGN` list of the region actually used | `u8` |
| Colour | `rgb` |
| Align: 0 left, 1 centre, 2 right | `u8` |
| Box: x, y, width, height | 4 × `u16` |
| Number of lines, at least 1 | `u8` |
| Lines | `str` for each |

Everything needed to draw a scene is in its own chunk.

### 9.9 ENDC

An empty payload. It marks the end of the file.

## 10. Player behaviour

### 10.1 Decoding during playback

A player reads the chunks up to and including `INDX` once. To show time *t*, it finds the scene with start ≤ *t* < end in the index, reads that `SCNE` chunk, and draws each subtitle with start ≤ *t* < stop. Scenes do not overlap in time, so at most one is needed at once. Seeking works the same way. A player SHOULD load the next scene early.

### 10.2 Drawing

A player:

- MUST use the line breaks, colour and box from the compiled file.
- MUST keep all of a subtitle's text and background inside its box. If a line is too wide in the player's font, condense it or make it smaller.
- MUST give each line an equal share of the box's height, and align it within the box as the align field says.
- SHOULD draw text at a size of five sixths of the line height, in a clear proportional sans-serif font.
- SHOULD draw a black background of at least 80% opacity behind the text.
- MUST apply the Unicode Bidirectional Algorithm to each line. Lines are stored in logical order.
- MUST position boxes relative to the picture, not to any bars around it.

### 10.3 Viewer settings

A player MAY let viewers change size, font, colours or background. If it makes text larger, it MUST keep to the overlap rule (7.4). It can do this by repeating the wrapping and placement in section 7 with larger metrics, using the regions in `REGN`. If a subtitle then fits nowhere, the player MUST use a smaller size for that scene.

Colour alone does not identify a speaker to every viewer. A player SHOULD be able to provide the character's name, for example to a screen reader or braille display.

## 11. Diagnostics

A compiler MUST report the code, the source line number and a message for each diagnostic. The wording is up to the compiler. Errors prevent a compiled file from being written. Warnings do not, but MUST NOT be hidden by default.

A compiler SHOULD keep checking after an error so that the author sees as many problems as possible at once.

### 11.1 Errors

| Code | Meaning |
| --- | --- |
| E001 | The header is missing or the version is not supported |
| E002 | The file is not valid UTF-8 |
| E003 | A line cannot be understood |
| E004 | A section is missing, repeated or in the wrong order |
| E005 | Something required is missing |
| E006 | A name or value is not valid |
| E007 | A name or key is repeated |
| E101 | A subtitle's stop is not later than its start |
| E102 | A scene starts before the previous one has finished |
| E103 | A subtitle uses a region that does not exist |
| E104 | A subtitle cannot be placed without overlapping another |
| E105 | A region is outside the picture or too small |

### 11.2 Warnings

| Code | Meaning |
| --- | --- |
| W001 | An unknown key was ignored |
| W101 | A custom region uses a default region's name and was ignored |
| W102 | A custom region covers the same area as a default region |
| W103 | A region extends outside the safe area |
| W201 | A key character was given a temporary colour |
| W202 | There were no unused colours, so two speakers share one |
| W203 | Two characters were given the same colour by the author |
| W204 | A colour is hard to read on black |
| W301 | A subtitle was shifted to avoid one in another region |
| W302 | A subtitle was moved to another region because there was no room |
| W303 | A word was split because it is wider than the region |
| W304 | Subtitles were out of time order and were sorted |
| W305 | An empty scene was dropped |

## 12. Security

Compiled files can come from untrusted sources. A decoder MUST:

- check every length and count against the data that remains before using it
- reject a file with a bad signature, a bad checksum, invalid UTF-8 or a box outside the picture
- check positions in the `CHAR` and `REGN` lists before using them
- limit memory use. Decoders SHOULD refuse a chunk larger than 16 MiB

Text, names and details MUST be treated as plain text and never as markup, links to open automatically or code.

## Appendix A. Grammar

This grammar uses ABNF (RFC 5234), with `%s` for case-sensitive strings (RFC 7405). It applies after comments and blank lines have been removed. `EOL` is LF or CRLF, and is optional at the end of the file.

```abnf
file          = header metadata subtitles
header        = %s"PC2 " 1*DIGIT "." 1*DIGIT EOL

metadata      = *WSP %s"[metadata]" *WSP EOL *( detail / character / region )
detail        = key *WSP ":" *WSP value EOL
character     = %s"character" SP name EOL *property
region        = %s"region" SP region-name EOL *property
property      = 1*WSP detail

subtitles     = *WSP %s"[subtitles]" *WSP EOL *scene
scene         = *WSP %s"scene" [ SP name ] EOL *scene-colour *subtitle
scene-colour  = *WSP ( %s"colour" / %s"color" ) SP name ":" *WSP colour EOL
subtitle      = *WSP time 1*WSP "-->" 1*WSP time *WSP
                "|" name "|" *WSP region-name *WSP "|" value EOL

key           = lower *( lower / DIGIT / "-" )
region-name   = lower *( lower / DIGIT / "-" )
time          = 2*3DIGIT ":" sixty ":" sixty "." 3DIGIT
sixty         = %x30-35 DIGIT
colour        = "#" 6HEXDIG / 1*lower
name          = 1*( WSP / %x21-7B / %x7D-7E / %x80-10FFFF )
value         = 1*( WSP / %x21-7E / %x80-10FFFF )
lower         = %x61-7A
EOL           = [ CR ] LF
```

Spaces and tabs around a name or value are not part of it. The rules in sections 3 to 6 narrow this grammar further.

## Appendix B. Writing guide

This appendix is advice, not a requirement.

1. Declare everyone who appears in more than a scene or two, and give each a different colour. Leave minor parts unlisted.
2. Give unlisted characters distinct names within a scene, such as "Porter 1" and "Porter 2". Two people with the same name get the same colour.
3. Use `bottom` for ordinary dialogue.
4. When people talk over each other, put each on the side where they stand, such as `bottom-left` and `bottom-right`.
5. Use `top` for sounds, or when the bottom of the picture has something worth seeing.
6. Start a new `scene` when the place, time or group of people changes. This is also when temporary colours are reset.
7. Use a custom region only where no default region fits, such as for translating a sign.
8. Let the compiler wrap long lines. Use `\n` only where the break matters.
9. Read the warnings. The file still compiles, but something will not look the way you wrote it.

## Appendix C. Not covered by version 1.0

- Italics, bold and other styling
- Live subtitles sent as they are written
- Several languages in one file
- Vertical text and ruby
- Storing PC2 inside MP4, Matroska or other containers
- A registered media type
