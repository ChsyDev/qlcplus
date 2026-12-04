# Live programming fork

This work targets the QLC+ 5 QML application on `feature/live-programming`.
It is an integration build, not a packaged Windows release.

## Moving fixtures from the keyboard

Add an XY pad and assign its fixture heads in Design mode. Set the existing
per-head ranges, reversals and pad ranges. Choose four movement keys and a
travel speed in its properties. In Operate mode, select **Move with keys**.
Hold a direction to move; Shift reduces speed tenfold. Opposite keys cancel,
and diagonals are normalized. Releasing the direction holds the position.
Only one pad owns keyboard movement at a time.

**Save position** records a normal scene containing only pan/tilt channels and
adds a pad preset. **Release**, Escape, hiding the pad or changing pages ends manual ownership.
Losing keyboard/window focus stops held movement and keeps the manual hold.
Normal release uses a 300 ms return toward
the current underlying playback target. A coarse/fine pair spanning universes
releases immediately. Fixture edits, disabling the pad and mode changes invalidate
ownership immediately. Loading a pad does not arm output or restore held keys.

Speed is a fraction of each fixture's full travel per second; mixed fixtures do
not necessarily move at identical degrees per second. Limits constrain requested
DMX positions, not independently measured physical motion.

## Shorter routes to a saved position

Enable **nearest equivalent pan** in the scene editor for position scenes that
should recall the same aim via another whole pan turn. The engine reads the
resolved current output and selects the nearest equivalent within the scene's
pan limits. It requires a verified pan travel above 360 degrees in the fixture
mode. Incomplete 16-bit targets retain their original bytes. Tilt is preserved;
the implementation does not flip the head or wrap a bounded axis through its
mechanical stop. Existing scenes retain exact-value recall by default.

## Live show builder

Open the Show Wizard entry to access the replacement builder. Select existing
fixture groups; their head order determines effect order. Set the recipe name,
families, palette, tempo, fades, intensity ceiling, phase seed and movement ranges.
Ambient, Energetic and Theatrical presets change tempo and fade settings only.
Static gobos and shutter/strobe generation are explicit opt-ins.

**Preview changes** stages native scenes, chasers and EFX without patch changes,
function insertion or DMX output. Review the list, then apply in Design mode.
The optional generated console page has effect buttons, an XY pad, native effect
timing controls, width/height controls for its first movement EFX and **Stop this
show**. Selecting multiple ordinary effect buttons layers their functions under
QLC+'s existing output arbitration; they are not mutually exclusive family banks.
Stop this show stops functions carrying that recipe identity and releases its pad.

Save the workspace to retain recipe metadata. Reusing the same recipe name keeps
stable generated identities. Edited, renamed, locked and running functions are
preserved. Select only the families to regenerate. A changed rig or function
invalidates an old preview; preview again before applying. Existing console pages
are preserved on regeneration, including manual layout edits. Newly added families
therefore need controls added manually to an existing page, or a separately named
recipe/page. There is no forced overwrite or conflict duplication workflow yet.

Generated pages are recorded as complete snapshots in the grouped undo action,
including recipe tags and all configured child controls.

## PDF fixture import

In Fixture Editor choose PDF import, select a local manual and relevant pages,
then extract. Text PDFs use local Qt PDF extraction; scanned pages require local
Tesseract on PATH. Review page images and every extracted row, correct channel,
mode, range, role and fine-byte mappings, and explicitly mark rows reviewed.
Reserved channels must be entered when needed to make each mode contiguous.
Supply manufacturer/model and only verified physical travel values.

Creating the definition validates ranges, overlapping capabilities, channel counts
and fine-byte pairing, writes and reloads a temporary QXF, then opens a new unsaved
definition for normal saving. It does not overwrite an installed definition.
Extraction is heuristic: difficult multi-column tables can require manual repair.
Ambiguous multi-head fine mappings need the normal editor. Source filename, page
and extraction method are visible during review; an archival provenance sidecar
and manual-revision field are not implemented.

## Building and verification

Build with the upstream Qt 6 dependencies and `-Dqmlui=ON`. Qt PDF development
files enable PDF text/render support; without Qt PDF the importer reports that
support is unavailable. OCR also needs a separately installed Tesseract executable.
The dedicated GitHub Actions workflow builds `qlcplus5`, `liveprogramming_test`
and the existing `vcxypad_test` and `vcbutton_test` on Ubuntu 24.04. Standalone movement mathematics
and populated QML smoke checks are under `tests/liveprogramming`.

Remaining acceptance work includes a Windows installer with Qt PDF/OCR dependency
handling, physical 8/16-bit moving-head testing, mixed-rig output trials, end-to-end
undo/redo with the running application's history thread, varied manufacturer PDF
fixtures and real focus/key-event testing. Unit tests use a stubbed history service;
they do not establish complete undo behavior. The broader plan's role/arrangement
wizard, complete live parameter banks, console layout merging and explicit conflict
choices remain future implementation work. Optional music arrangement and other
suggestions from the plan remain excluded.
