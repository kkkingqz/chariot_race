# ADR 0027 — Section types in their own colours, with a legend
Status: accepted-for-prototype
Date: 2026-12-24

## Context and evidence
Owner, 2026-12-24 (game UI task, item 4): "visual display of the different track sections". Asked back, the owner agreed to an own colour per section type and a legend, and said no labels on the map. Until now (G1, ADR-0018) the map drew every section on the same sand: rough ground was hatched, a narrowing had stone wedges at its ends and closed lanes filled, an obstacle section showed only its obstacles; straight and turn looked alike.

## Decision
- **Colour tokens** (viewer/design/tokens/RaceColors.md, generated into `ArenaTokens`): `section.straight` (= `arena.sand`), `section.turn`, `section.rough`, `section.rough.hatch`, `section.obstacle`, `section.narrow`, light and dark. Five different hues in each theme (sand, pale blue, tan, salmon, lilac; dark: the same hues darkened), so the legend tells them apart; the marks of ADR-0018 stay on top (rough hatching now in `section.rough.hatch`, darker than the tan; `arena.sand.hatch` keeps filling a narrowing's closed lanes).
- **Map** (race_vector_prepare): after the sand band, each section that is not a straight fills its stretch of the band with its colour (`sectionColorToken(kind)`), across every lane; then the marks, lane dashes and the rest as before. Static ops only, so a frame costs nothing more. The same picture serves the race window, the pre-start track preview and the recording viewer.
- **Legend** (race_viewer `SectionLegend`, `SectionSwatch`): the race window shows, in the bottom left corner of the map on a slightly see-through card, a swatch and the name of each section type the race's track has, once each, in track order; it does not zoom or move with the map. The pre-start track tab shows the same legend under the preview, and each section row's kind icon sits on its colour. No text is drawn on the map itself.

## Alternatives
Colouring only a strip at the wall: hard to see at the default zoom. Labels or icons along the track: the owner said no labels on the map. A fixed legend of all five types: it would name types the track does not have.

## Contract/version impact
None outside the viewer: new colour tokens; the race, the protocols and the files are unchanged.

## Verification
viewer/packages/race_vector_prepare/test/race_model_test.dart (each section type has a colour token in both themes, five different colours per theme, rough, obstacle and turn stretches filled, a straight not; rough hatching still denser with roughness); viewer/apps/race_viewer/test/game_test.dart (the map's legend names exactly the race's section types); prestart_test.dart (the legend under the preview, the colour of a section row); goldens re-recorded (arena, race and pre-start pictures). Played under Xvfb with the real host.
