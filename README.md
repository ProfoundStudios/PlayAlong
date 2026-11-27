# PlayAlong

A VST3 instrument for FL Studio (and other hosts) that writes a **16-bar
improvisation** over your **chord progression or scale**, in the style of a
**violin, cello, piano or guitar**, and **humanises** it: every note has its own
velocity and sits slightly off the grid, the way a player would play it. A
built-in sound for each instrument lets you hear it straight away; then drag the
MIDI into FL Studio and put your own violin, cello, piano or guitar on it.

![PlayAlong](docs/screenshot.png)

## How to use it in FL Studio

1. Add **PlayAlong** to the Channel rack (it is an instrument) and open it.
2. **Improvise over**: choose
   * **Chord progression**: type the chords and press Enter, or pick one of the
     **Presets** (in the key next to it). PlayAlong works out the key.
   * **Scale**: pick a key and any of 71 scales and modes.
3. **Instrument**: Violin, Cello, Piano or Guitar. Each plays in its own style
   (below).
4. **Feel**: *Density* (Calm, Flowing, Busy), *Humanize* (how much timing,
   length and velocity vary) and *Swing*.
5. Press **Play** (or the space bar) to hear it. When FL Studio plays, the solo
   loops in sync with the song. The chords play softly underneath
   (*Hear chords*).
6. **New idea** writes another solo. **<** and **>** step back and forward
   through your takes, so you can return to one you liked.
7. Drag **Drag solo** into FL Studio's piano roll or playlist. **Drag chords**
   gives the chords as a simple pad. **Save MIDI...** saves the solo, the solo
   plus chords (two tracks), or the chords.

### Typing chords

| You type | You get |
| --- | --- |
| `Am7 D7 Gmaj7 Cmaj7` | one chord per bar |
| `Dm7 G7 \| Cmaj7 \| % \|` | bars separated by `\|`; chords in a bar share it; `%` repeats the bar |
| `A7 - - D7` | `-` holds the chord for another beat |
| `Am:2 F C G x2` | `:2` or `x2` holds a chord for 2 bars |

Any common spelling works: `Am`, `A-`, `Amin`, `F#m7b5`, `F#ø`, `Bb7(#9)`,
`E7alt`, `Cmaj9`, `CΔ7`, `Bdim7`, `Gsus4`, `C6/9`, `Am(maj7)`, `C/E`, `C5` ...
A progression shorter than 16 bars repeats to fill them.

**Drop a MIDI file** on the plugin (or *Load MIDI...*): if it has chords they
become the progression (you can drag chords straight from RootNoteMaker); if it
is a melody, PlayAlong picks the scale it fits.

## How each instrument plays

| Instrument | Style |
| --- | --- |
| **Violin** | Singing legato lines in a high register. Notes slur into each other (overlapping slightly, which triggers legato in string libraries), slides into upward leaps, grace notes, the odd trill on long notes, détaché notes now and then, 3rd and 6th double stops at phrase ends. Dynamics (CC1) and expression (CC11) swell with each phrase. |
| **Cello** | Broad, lyrical lines low down: longer notes, wider leaps and arpeggio shapes, portamento slides, 5th and 6th double stops, slower and deeper vibrato in the preview. CC1 / CC11 phrase dynamics. |
| **Piano** | Right hand: runs, triplets, chromatic approach notes, octaves at the climax, 3rds and 6ths under long notes, a chord to finish. Left hand: changes through the solo, from held shell voicings, to comping, to broken-chord 8ths, to block chords; voice-led, slightly rolled, with sustain pedal (CC64) on the chord changes. |
| **Guitar** | Lead-guitar licks: pentatonic phrasing (with the blue note in minor keys), syncopation and off-beat entries, repeated-note runs, slides and bends shown as grace notes, 4th and 3rd double stops, ghost notes, shorter picked notes. |

### How the solo is built

* **Phrases**: four 4-bar phrases with breaths between them: a statement, an
  answer that reuses its opening motif, a development that sequences a fragment
  of it, and a climax that peaks around bar 13 and resolves to the home note.
* **Notes**: chord tones on the strong beats, scale tones and chromatic
  approach notes in between, steps preferred and leaps balanced by a step back.
  Over each chord the scale follows the chord (E7 in A minor uses A harmonic
  minor; D7 in C raises the 4th).
* **Humanising**: velocity follows the solo's overall shape, each phrase's
  swell, the beat (downbeats accented, off-beats lighter), the line's height
  (higher is louder) and a little randomness, and never repeats exactly from
  one note to the next. Timing drifts a few milliseconds early or late (strings
  lean slightly behind the beat), and lengths vary. At *Humanize 0* the notes
  sit on the grid but the dynamics are still shaped.

The same take always gives the same solo, so a saved FL Studio project reloads
exactly as you left it.

## Plugin size

**Size** (top right) scales the whole plugin from 75% to 200%; you can also drag
the bottom-right corner. The size is remembered when you reopen the plugin and
saved with the project.

## Building

Requires CMake 3.22+ and a C++17 compiler (Visual Studio 2022 on Windows, Xcode
on macOS). JUCE 8 is downloaded automatically, or pass `-DJUCE_DIR=/path/to/JUCE`.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target PlayAlong_VST3
```

The plugin ends up in `build/PlayAlong_artefacts/Release/VST3/PlayAlong.vst3`.
Copy it to `C:\Program Files\Common Files\VST3` (Windows), then in FL Studio open
*Options > Manage plugins* and click *Find plugins*. On Windows the C++ runtime
is linked statically, so the plugin does not need the Visual C++
Redistributable. Only a 64-bit VST3 is built (no VST2).

`.github/workflows/build.yml` builds and tests on every push. Run it by hand
(*Actions > Build > Run workflow*) with a version such as `v0.1.0` to publish a
Release with the Windows zip and the test results.

### Tests

* `PlayAlongCoreTests`: chord spellings and round trips, progression syntax,
  key detection, chord scales; for every instrument, 54 solos over three
  harmonies, three densities and six seeds, checking range, length, velocity
  variety, chord tones on strong beats, scale use, the ending, the climax,
  humanised timing, phrasing and each instrument's idioms; density, swing,
  determinism, controllers, 3/4 time; the preview sounds at 44.1, 48 and 96 kHz
  and their tuning.
* `PlayAlongWorkflowTest`: runs the plugin in-process; types chords, clicks
  each instrument, new ideas and takes, Humanize and Density, scale mode and
  presets, plays in sync with MIDI out, exports and re-imports MIDI, Size, and
  saves and reloads.
* `PlayAlongHostTest`: loads the built `.vst3` like a DAW (scan as an
  instrument, parameters, editor, MIDI input, loading a project and playing it,
  save and reload).

## Licence

PlayAlong is built on JUCE 8, which is available under AGPLv3 or a commercial
JUCE licence (free "Starter" tier for small revenue). Choose one before
distributing the plugin.
