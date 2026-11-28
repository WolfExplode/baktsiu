# Comparing media in Bak-Tsiu

Drop images, videos, or a saved `.bts` session into the window. Press **Tab** to open the inspector. Left-click a row to select the left source and right-click a row to select the right source. Drag rows to reorder the list.

**Split** overlays the pair with a movable divider. **Columns** puts each source in its own pane. Pan and zoom apply to both panes. Hold **Alt** while panning to offset one pane, then press **Alt+C** to align the offsets again.

Press **A/D** or the arrow keys to step the left selection through images. If it reaches the right selection, both advance. Press **X** to exchange the pair. Click the name-tag icon to hide the filenames. Hover over the right edge to peek at the properties panel or click its handle to pin it.

## Inspect pixels

Hold **Z** for a temporary 72x close-up. At high magnification, the viewport draws a pixel grid and RGB values. The footer shows the pixel coordinates. Expand **Histogram** in the properties panel to inspect the RGB distribution on supported GPUs.

The toolbar contains the output primaries, exposure, gamma, channel and tone-mapping controls. Right-click exposure or gamma to reset it. Click a flip icon to flip the left source or right-click to flip the right source. Right-click an input color property in the panel to change it. Right-click the warning icon to select difference, heatmap, overflow or underflow markers. Click the icon to toggle their display.

## Compare video

Open two clips with **Split** or **Columns**. The transport controls a shared timeline. Adjust the left or right offset below the timeline to align corresponding events. Each clip holds its first or last frame outside its time range. Playback is silent for visual comparison.

| Action | Control |
| --- | --- |
| Open media or session | Ctrl+O or drop files |
| Export session | Ctrl+E |
| Undo import, removal, clear, or reorder | Ctrl+Z |
| Reload left source | F5 |
| Remove left source / clear list | Delete or Backspace / Ctrl+Shift+W |
| Toggle split / columns | S / C |
| Cycle candidates / exchange sides | A or D / X or Up |
| Pan / independently pan one column | Middle drag / Alt+middle drag |
| Zoom at cursor | Wheel, Ctrl+middle drag, or left+right drag |
| Double / halve zoom | + / − |
| Actual pixels / fit | F / Shift+F |
| Temporary pixel close-up | Hold Z |
| Toggle warnings / smoothing | W / Q |
| Play or pause | Space or double-click video |
| Step one frame | Comma / period |
| Seek five seconds | Left / right arrow |
| Scrub from viewport | Shift+right drag, or left drag in single view |
| Loop / restart | L / R |
| Move window | Right drag |
| Show controls | F1 |

Sessions store an ordered list of file references. Older Bak-Tsiu sessions use the same format. Relative references resolve against the session file’s directory. Keep the source media accessible when reopening a session.
