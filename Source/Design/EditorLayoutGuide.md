# Plugin editor layout and colours

[EditorLayout.svg](EditorLayout.svg) is the reference for the JUCE editor. Use the grid overlay below when changing the room selector or dial alignment. Update the source SVG alongside the JUCE editor when a design moves into code.

## Control grid

![Two-row editor grid. Dashed grey squares show the cells and dashed teal squares show the centered dial and caption footprints. The small Early Reflections and Late Reverb Mix dials sit on their panel outlines.](EditorLayoutGrid.png)

The design fits a 753 × 629 editor. The control matrix uses 109.6 × 109.6 logical-pixel cells, 9 px gutters, and 20 px between the top panel outlines and the first grid row. The eight main dials use a 60 px arc diameter. Center each dial and its caption as one 88 × 88 px group, leaving 10.8 px of clearance on each side. Place the caption below the dial. If a layout change needs more room, resize the window to retain the cell clearances and gutters.

| Row | Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
| --- | --- | --- | --- | --- | --- |
| Top | Early Reflections room list | Room list continues | Decay Time | Matrix Rotation | Dry/Wet Mix |
| Bottom | Mod Amount | Mod Rate | Damping | Stereo Bleed | Bleed Delay |

Early Reflections occupies the upper-left two cells. Late Reverb occupies the middle two top cells and the left three bottom cells. Output occupies the last top cell and the last two bottom cells. Use stepped outlines where the panels meet. The two smaller stage Mix dials sit on the top outline of their respective panels, with equal right insets and their captions to the right, interrupting the outline. The Glow panel sits below the grid and stops at the meter column. The meter column extends to the lower edge of the Glow panel.

Show all five room IRs in one vertical list, with one circular selector per room. Use a filled teal dot for the selected room. Draw each RT60 bar beneath its room name at 50% opacity. Scale the widths linearly against the longest recorded RT60 and show the values in seconds to two decimal places in a right-aligned column. Use the recorded RT60 column from the binaural RIR measurements. The IR resource table stores the values used by the room display and stereo bleed timing. [ConvolutionManager.h](../ConvolutionManager.h)

| Room | Recorded RT60 (s) | Analysis length (s) |
| --- | ---: | ---: |
| Aula Carolina | 7.08 | 9.75 |
| Lecture | 1.29 | 1.30 |
| Meeting | 0.63 | 0.65 |
| Office | 0.65 | 0.65 |
| Stairway | 1.95 | 1.96 |

## Colour palette

| Role | Colour | Placement |
| --- | --- | --- |
| Editor background | `#171B1C` | Window and gaps in panel outlines |
| Control panel fill | `#222829` | Early Reflections, Late Reverb, Output and the meter panel |
| Recessed surface | `#111718` | Knob bodies and Glow field |
| Inactive track | `#343E3F` | Rotary arc tracks and meter lanes |
| Panel outline | `#FFFFFF` at 80% opacity | Thin outlines, interrupted at headings and the small Mix dials |
| Primary text | `#EAF0EE` | Headings, room names and primary controls |
| Muted text and accents | `#A6B6B2` | Readouts, secondary Output controls and inactive room rings |
| Teal | `#63D4BC` | Early Reflections, selected room dot and input meters |
| Blue | `#77BFEB` | LBCF, most Late Reverb dials and output meters |
| Amber | `#EFB36E` | Matrix glow and Matrix Rotation dial |
| Lavender | `#B9A2F5` | All-pass glow and Late Reverb Mix dial |
| RT60 bar | `#438E80` at 50% opacity | Behind the room names |
| Meter overload | `#FF8F85` | Peak and RMS meter lanes above 0 dB |

Use one horizontal gradient across the Glow field so adjacent stages blend at their edges. The anchors run from pale mint Dry (`#A3F0D4`) through teal Early Reflections, blue LBCF, amber Matrix and lavender All-pass. Use successive teal/cyan, blue/neutral and amber/lavender transition stops to keep the joins smooth. The overlapping masks give the glow its cloudy edges. Keep Dry the sharpest, Early Reflections softer, and LBCF softer still. Live RMS changes intensity while the stage hue comes from the gradient. [ReverbGlowGraph.h](../ReverbGlowGraph.h) · [ReverbMeterPanel.h](../ReverbMeterPanel.h)
