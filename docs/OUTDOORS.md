# Weather, water, wind and the phone itself

Everything here is off until a game asks for it, so a game that does not looks as it did before.

## Weather and the hour

`engine.draw.view` returns a picture with `mood` set to `engine.draw.still()`. Change what you need before you return it:

```
view.mood.time = s.time        // seconds; moves the wind, the water, the mist and the clouds
view.mood.real = 2             // light as in nature, with a sky, clouds and their shadows
view.mood.snow = 0.6
view.mood.mist = 0.3
```

`real` 1 is the same light without the sky. The colours of the light, the air and the sky are linear then, so a game that switches it on
picks them anew. `leaves`, `wet`, `glow`, `clear`, `strength` and `roof` are described in `core/draw.blood`. A thing with
`SHELTERED` in its `marks` stays dry, and so does everything with bones; one with `UNSHADED` casts no shadow.

## What a material can say

glTF has no word for some things, so the engine reads them from a material's custom properties. In Blender, add them under
*Custom Properties* of the material, as whole numbers, and export with *Custom Properties* on.

| Property | Meaning |
|---|---|
| `water` = 1 | A lake or the sea, with waves and foam. The red of the vertex colour says how deep it is: 0 at the shore |
| `wrap` = 1 | The picture is laid on from three sides, so large ground needs no careful UV map |
| `sides` = 1 | Seen from both sides, such as a leaf made of one sheet. Blender's own *double-sided* is not used, as it is on for nearly everything |
| `wind` = 1 | The second UV map holds how far the wind moves a corner, in metres, and how much it lights up when `mood.glow` does |

Gloss needs no property: a *Roughness* under 0.5, any *Metallic*, a *Normal Map*, a picture for roughness and metal, a *Coat* or a *Transmission*
in Blender's material does it. Such a surface is drawn by a longer program, so leave the rest dull on a phone. What is cut (`MASK`) has no
gloss, a normal map needs the first UV map; one on a second map is left out.

Vertex colours are read without asking. A picture can also be a PNG file of its own beside the model, named by `uri`; models that
name the same one share it. It is read once, so a change to it shows when the game starts again.

## Slower and faster phones

`view.finish` 1 draws the picture at 85 percent of the screen's size and stretches it, 2 at 70 percent and without the shadows of small things.
The interface stays sharp. `view.pace` is the most pictures a second on a phone; above 60 it asks the screen for more.

## The phone

- **Typing:** answer `text_wanted` with the question, a line break and what stands there now. The phone opens its own keyboard, and `text`
  brings up to 60 letters back. On Windows the keys go straight to the game.
- **The clock:** `now` brings the seconds since 1970 and the hour of the day before every picture.
- **Buttons and icons:** `sheet_name` names one PNG in `models/`; `engine.ui.picture` and `engine.ui.framed` cut pieces out of it.
- **On Android only,** when a game exports them: `engine_felt` (1 a tick, 2 a knock, 3 a jolt, without a permission), `engine_margin` (how much
  of a side the camera hole takes, in screen heights) and `engine_link_wanted` (a page or a `mailto:` letter to open; `{about}` in it becomes the
  version and the phone's model). `platform/android/feel.c`, `edge.c` and `files.c` have their exact form.
- **A name of its own:** a game with an `AndroidManifest.xml` in its folder uses that one. With
  `<meta-data android:name="whole_screen" android:value="true"/>` in its activity it also fills the strip beside the camera hole.
