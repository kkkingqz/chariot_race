# ADR 0027 — Section types in their own colours, with a legend
Status: accepted-for-prototype
Date: 2026-12-24

## Context and evidence
Owner, 2026-12-24 (game UI task, item 4): "visual display of the different track sections". Asked back, the owner agreed to an own colour per section type and a legend, and said no labels on the map. Until now (G1, ADR-0018) the map drew every section on the same sand: rough ground was hatched, a narrowing had stone wedges at its ends and closed lanes filled, an obstacle section showed only its obstacles; straight and turn looked alike.

## Decision
- **Colour tokens** (viewer/design/tokens/RaceColors.md, generated into `ArenaTokens`): `section.straight` (= `arena.sand`), `section.turn`, `section.rough`, `section.rough.hatch`, `section.obstacle`, `section.narrow`, light and dark. Five colours per theme that differ in hue and in lightness (light: sand, pale blue, tan, salmon, lilac; dark: dark sand, blue, brown, near-black red, violet), so every pair stays at least ΔE 10 apart as seen and as seen with deuteranopia or protanopia, and the legend can be matched to the map; the marks of ADR-0018 stay on top (rough hatching now in `section.rough.hatch`, darker than the tan; `arena.sand.hatch` keeps filling a narrowing's closed lanes).
- **Map** (race_vector_prepare): after the sand band, each section that is not a straight fills its stretch of the band with its colour (`sectionColorToken(kind)`), across every lane, a few centimetres past each end so two coloured sections meet without a seam; then the marks, lane dashes and the rest as before. Static ops only, so a frame costs nothing more. The same picture serves the race window, the pre-start track preview and the recording viewer.
- **Legend** (race_viewer `SectionLegend`, `SectionSwatch`, `MapLegend`): the race window and the recording viewer show, in the bottom left corner of the map on a slightly see-through card, a swatch and the name of each section type the race's track has, once each, in track order; it does not zoom or move with the map and takes no touches, so the map pans and zooms under it. The names are the game's own section words (one source for the legend, the section rows and the log). The pre-start track tab shows the same legend under the preview, and each section row's kind icon sits on its colour. No text is drawn on the map itself.

Crew badges keep their sand halo (`badge.halo`) on coloured sections; lane dashes are fainter on the rough colour. Both are cosmetic and left as they are.

## Alternatives
Colouring only a strip at the wall: hard to see at the default zoom. Labels or icons along the track: the owner said no labels on the map. A fixed legend of all five types: it would name types the track does not have.

## Contract/version impact
None outside the viewer: new colour tokens; the race, the protocols and the files are unchanged.

## Verification
viewer/packages/race_vector_prepare/test/race_model_test.dart (each section type has a colour token in both themes, every pair at least ΔE 10 apart as seen and with deuteranopia and protanopia, rough, obstacle, turn and narrow stretches filled, a narrowing's closed lanes on top, no slice over a straight; rough hatching still denser with roughness); viewer/apps/race_viewer/test/game_test.dart (the map's legend names exactly the race's section types, stays inside the map and clear of the fit button at 960x600 and in the dark theme, and the map pans under it); prestart_test.dart (the legend under the preview names only the track's types, the colour of a section row); the design previews (viewer/design/symbols/preview/scene-*.svg) redrawn; goldens re-recorded (arena, race and pre-start pictures). Played under Xvfb with the real host.

## Review — 2026-12-24
A no-context review found no high issues and one medium, fixed: in the dark theme four of the colours had the same lightness and differed only in hue, so for colour-blind eyes straight and obstacle, turn and narrowing were the same (now every pair differs in lightness too, checked by a test). Low ones, all fixed: the legend card took the map's drags and wheel; a function sat under the preparer's doc comment; SymbolSpec and the design previews lacked the section colours; three versions of the section names; a name lookup that could fail at run time (now a switch the compiler checks); possible seams between coloured sections; the recording viewer had colours without a legend; tests for the narrowing, for straights left uncoloured, for types left out of the legend and for the smallest and dark window; ADR-0018 said superseded where it is extended. Left as is: the sand halo of crew badges on coloured sections.
