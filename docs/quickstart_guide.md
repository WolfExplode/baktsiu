# Comparing media in Bak-Tsiu

Drop images, videos, or a saved `.bts` session into the window. Press **Tab** to open the inspector. Left-click a row to select the left source and right-click a row to select the right source. Drag rows to reorder the list.

**Split** overlays the pair with a movable divider. **Columns** puts each source in its own pane. Pan and zoom apply to both panes. Hold **Alt** while panning to offset one pane, then press **Alt+C** to align the offsets again.

To screen a group of images, keep your preferred image on the left. Press **D** to advance the right candidate and **X** to swap it to the left. Disable **View → Show filenames** to hide viewport and status labels. Close the inspector to hide the file list.

## Inspect pixels

Hold **Z** over an image for a temporary close-up. At high magnification, the viewport draws a pixel grid and numeric RGB values. The inspector shows pixel coordinates and linear ACES AP1 values after input conversion and exposure adjustment. On supported GPUs it also shows RGB histograms with logarithmic count scaling.

Use **Color** to change exposure, display gamma, output primaries, channel, or ACES tone mapping. The inspector controls input encoding, input primaries and flips independently for each side. Under **Warnings**, select a magenta difference overlay or a heatmap, then enable **Show warnings**. Differences use Lab color distance and account for alpha. Shadow and highlight markers flag clipped values.

## Compare video

Open two clips with **Split** or **Columns**. The transport controls a shared timeline. Adjust a clip’s **Start (s)** in the inspector to align corresponding events. Each clip holds its first or last frame outside its time range. Playback is silent for visual comparison.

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
| Scrub from viewport | Shift+right drag, or left drag in single and column views |
| Loop / restart | L / R |
| Move window | Right drag |
| Show controls | F1 |

Sessions store an ordered list of file references. Older Bak-Tsiu sessions use the same format. Relative references resolve against the session file’s directory. Keep the source media accessible when reopening a session.
