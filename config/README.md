# CONFIG README

### Last updated by Michael M 12.29.26

All config lives in `config/`, alongside this README, and is split across two files. Each line is used for a different setting, and lines that begin with a # indicate a comment line. This README is a guide to what each specific config option does. Config is read every time the app starts, so changes only need an app restart, not a rebuild (you do not need to run the `make` command, only `make RunRelease`).

## CONFIG FILES

```
config/
  system_config.txt          <- always loaded; selects a window config with WINDOW_CONFIG
  configREADME.md
  canonical_configs/         <- shipped window config templates
    window_config_horizontal.txt
    window_config_vertical.txt
    window_config_16_9.txt
    window_config_1_1.txt
  custom_configs/            <- user-made window config variations
```

**system_config.txt** holds the settings that belong to the machine and installation rather than to a particular display setup. It is always loaded from `config/system_config.txt`. It selects which window config to load with `WINDOW_CONFIG` (see System config). The change from standard grid mode to 1x1/grid of one mode for single monitor display you must change the `WINDOW_CONFIG` in the system config to point to a custom config file.

**Window configs** hold the settings for one display/installation template (canvas size, layout generation, select filters, and so on). Canonical templates live in `canonical_configs/`; your own variations go in `custom_configs/`. Copy a canonical file into `custom_configs/` and give it a new name to make a variation.

## RULES

- The window config is loaded first and `system_config.txt` second, so if a setting appears in both files, **system_config.txt wins**.
- `SELECT` and `EXPAND_RANGE` can appear on multiple lines and build up a list. If `system_config.txt` contains any `SELECT` lines, every `SELECT` line in the window config is ignored (the same for `EXPAND_RANGE`), so the system file replaces the list rather than adding to it.
- All paths, in either file, are relative to the `config/` folder that holds `system_config.txt`.
- The app stops with an error before opening any window if `system_config.txt` is missing, if `WINDOW_CONFIG` is not set, or if the file it points to does not exist. The error shows the full path it looked for. The startup log shows which window config was loaded.

**Where each setting goes:**


| File              | Settings                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| system_config.txt | `WINDOW_CONFIG`, `OUTPUT_MODE`, `SYPHON_NAME`, `PREVIEW_WIDTH`, `PREVIEW_HEIGHT`, `WINDOW_DECORATED`, `VIDEO_ASSET_PATH`, `VIDEOS_CSV_PATH`, `ARRANGEMENTS_PATH`, `AUDIO_PATH`, `CYCLE_RESET_DURATION`, `CYCLE_RESET_COUNT`, `MIN_VIDEO_LENGTH`, `SCALE_SELECT`, `RATIO_ROUND_DECIMALS`, `AUDIO_SURROUND`, `AUDIO_FADE_DURATION`, `AUDIO_CHANNEL_MAP`, `AUDIO_CHANNEL_GAINS`, `AUDIO_DEVICE`, `SECONDARY_WINDOW_ENABLED`, `SECONDARY_WINDOW_WIDTH`, `SECONDARY_WINDOW_HEIGHT` |
| window config     | `BOX_WIDTH`, `BOX_HEIGHT`, `VIDEO_FADE_DURATION`, `KEY_VIDEO_MIN_LENGTH`, `SELECT_MODE`, `SELECT`, `EXPAND_RANGE`, `EXPAND_FALLBACK`, `PACKING_STOP_AREA`, `ITEM_BREAK_SCALE`, `ITEM_BREAK_CHANCE`, `BREAK_BOX_MIN_ITEMS`, `BREAK_BOX_MAX_ITEMS`, `BREAK_BOX_FILL_ATTEMPTS`, `IGNORE_FINGERPRINT`, `LAYOUT_MAX_ATTEMPTS`, `LAYOUT_STALE_THRESHOLD`, `LAYOUT_PHASES`, `PLACEMENT_AREA_EXPONENT`, `PLACEMENT_TOP_K`, `WEIGHT_NORMALIZATION`, `MAX_ITEMS`, `HEAVY_LAYOUT_ITEMS`, `AFTER_HEAVY_MAX_ITEMS` |


Technically any setting is read from either file; the table is the intended layout. Settings the app does not recognize are ignored, but each one logs a warning at startup naming the setting and the file it is in (e.g. `Unknown setting 'PACKING_STOP_ARA' in window_config.txt`). Deprecated settings that are now hard-coded get their own warning pointing to HARD-CODED SETTINGS. `WINDOW_CONFIG` inside a window config is also ignored with a warning, since it is only read from system_config.txt.

## SYSTEM CONFIG

These settings belong in `system_config.txt`. Section order below matches that file: which window config to load, how the canvas is displayed, asset paths, cycle reset, video selection, keyboard controls, audio, and the secondary window.

### WINDOW CONFIG

**WINDOW_CONFIG** = Path to the window config to use, relative to the `config/` folder, e.g. `WINDOW_CONFIG = canonical_configs/window_config_horizontal.txt` or `WINDOW_CONFIG = custom_configs/my_gallery.txt`. Absolute paths also work. This setting is read only from `system_config.txt`. Shipped templates are horizontal, vertical, 16:9, and 1:1. They are approximations of the ideal settings for each installation setup.

### OUTPUT

`OUTPUT_MODE` controls how the master composition canvas is published. Canvas size is `BOX_WIDTH` and `BOX_HEIGHT` in the window config (see Output under Window config): the resolution used for arrangement generation, the offscreen FBO, and, in Syphon mode, the image published to QLab or another Syphon client software. That canvas is not the OS window size once `OUTPUT_MODE = syphon`.

**OUTPUT_MODE** = Options: [`window`, `syphon`] Controls how the master canvas is published. Unknown values log a warning and fall back to `window`. (default = window)

- **window** — the app opens an OS window at `BOX_WIDTH` × `BOX_HEIGHT` and draws the composition directly into it. This is the original spanning mode: size the window to the combined projector resolution, and macOS routes each pixel region to each display. No other software is required.
- **syphon** — the composition is rendered offscreen at `BOX_WIDTH` × `BOX_HEIGHT` and published as a single Syphon server. QLab (or any Syphon client) should take that one feed and split / warp / edge-blend it onto the projector stages. The OF window is only a local preview at `PREVIEW_WIDTH` × `PREVIEW_HEIGHT`; it is not the production output.

**SYPHON_NAME** = The name of the Syphon server this app publishes. In QLab, add a Syphon input (or a camera/Syphon patch) and select this name. (default = Taking Stock)

#### SYPHON PIPELINE

1. Run OF App
2. Open QLab
3. Go to top of screen, File -> Workspace Settings -> Video -> Video Inputs
4. Make a new input patch
5. Set device to taking stock app
6. Close settings window and go to the main workspace
7. Create a new camera cue
8. in I/O set video input to patch 1 or patch corresponding to the input patch created in setp 4

**PREVIEW_WIDTH** = Width in pixels of the OF preview window when `OUTPUT_MODE = syphon`. Ignored in window mode. The preview letterboxes the master canvas to fit. Match the canvas aspect ratio to avoid large black bars (e.g. a 3840×1080 canvas previews well at `800` × `225`). (default = 400)

**PREVIEW_HEIGHT** = Height in pixels of the OF preview window when `OUTPUT_MODE = syphon`. Ignored in window mode. (default = 400)

The window (the spanning window in `window` mode, or the preview in `syphon` mode) always opens at `(0, 0)`, the top-left corner of the primary display. This position is hard-coded.

**WINDOW_DECORATED** = Options: [true, false] When `false`, the window opens without a title bar or borders — the correct mode for installation spanning. When `true`, the window has a normal macOS title bar, which is useful for development, debugging, and for moving the Syphon preview. A decorated window is also resizable (including macOS full screen via the green button). In `window` mode the canvas always stays at `BOX_WIDTH` × `BOX_HEIGHT`, centered, with black filling any extra space; if the window is smaller than the canvas, the edges are cropped. In `syphon` mode the preview scales to fit the window, and the Syphon feed itself is unaffected. A borderless window (`false`) is never resizable. (default = false)

#### Syphon mode: QLab / projection mapping

Use this when another application (typically QLab) owns the projector stages, edge blend, overlap, and masks.

**Steps:**

1. Set `OUTPUT_MODE = syphon`. In the window config, keep `BOX_WIDTH` / `BOX_HEIGHT` at the master image size (usually the combined content resolution). Do not bake projector overlap into the OF canvas — QLab handles blend and correction.
2. Set `SYPHON_NAME` to a stable name and note it.
3. Set `PREVIEW_WIDTH` / `PREVIEW_HEIGHT` to a small window you can keep on the operator display. The preview opens at `(0, 0)`; `WINDOW_DECORATED = true` gives it a title bar so it can be moved.
4. Rebuild (`make`) and run. The app logs the Syphon server name and canvas size at launch.
5. In QLab, add one Syphon source matching `SYPHON_NAME`. Split that single image into two (or more) stages for the projectors. Edge blend, overlap, and screen-specific masks stay in QLab.

The OF window titled **Taking Stock - Preview** is a scaled local view of the same master frame that Syphon publishes. Closing or covering it does not stop the Syphon feed; the feed is rendered offscreen.

The preview window can be resized only when `WINDOW_DECORATED = true`; the preview scales to fit while the Syphon feed stays at `BOX_WIDTH` × `BOX_HEIGHT`.  

### PATHS

All paths are relative to the `config/` folder that holds system_config.txt. Since `audio/`, `videos/`, and `arrangements/` sit next to `config/`, they start with `../` (e.g. `AUDIO_PATH = ../audio`). Absolute paths also work.

**VIDEO_ASSET_PATH** = This is a path to the folder which contains all the video files that will be used in the render
**VIDEOS_CSV_PATH** = This is a path to the csv file which contains all the information about the video files that will be used in the render
**ARRANGEMENTS_PATH** = This is a path to the folder where all generated arrangements will be saved.
**AUDIO_PATH** = Base path to the audio directory. The app appends `stereo` or `quad` automatically depending on `AUDIO_SURROUND`, so the actual search folder is `AUDIO_PATH/stereo` when `AUDIO_SURROUND = false` and `AUDIO_PATH/quad` when `AUDIO_SURROUND = true`. The app matches each arrangement's key video `cluster_no` value against filenames in that subfolder — any file whose name contains the `cluster_no` string is used as that arrangement's audio.

### CYCLE INFO

Videos always loop for as long as their arrangement is on screen (formerly `VIDEO_LOOP`, now hard-coded to `true`).

**CYCLE_RESET_DURATION** = Duration in seconds to hold a black screen when a cycle reset fires (see `CYCLE_RESET_COUNT`). The app fades/cuts to black normally as part of the transition to the next arrangement, then holds black for this duration before resuming. This gives AVFoundation time to complete any pending async video teardowns that have accumulated, acting as a periodic cleanup to maintain long-run stability. Set to `0` to disable the black hold even if `CYCLE_RESET_COUNT` is set. The hold occurs seamlessly — the next arrangement's videos are already loaded and ready when black clears. (default = 5)

**CYCLE_RESET_COUNT** = Number of arrangements to display before triggering a cycle reset (the black-screen hold controlled by `CYCLE_RESET_DURATION`). For example, `CYCLE_RESET_COUNT = 20` triggers a reset every 20 arrangements shown. Set to `0` to disable the cycle reset entirely. Arrangements are now picked randomly from the full pool on each transition with no forced ordering, so this count-based trigger replaces the old behavior of resetting only after every arrangement had been shown exactly once. (default = 0)

### VIDEO SELECTION

**MIN_VIDEO_LENGTH** = Minimum duration in seconds a video must have to be accepted into the pool. Any video in the CSV with a duration shorter than this value — including videos with no duration data — is discarded at load time and will never appear in any arrangement. Set to `0` to keep all videos regardless of length. (default = 0)

**SCALE_SELECT** = Options: [true, false] When `true`, the app uses the `width` and `height` columns in `installation.csv` together with the `_scale_<N>` suffix in each filename to group scale variants of the same video. At slot-assignment time, it picks the **smallest scale variant whose pixel dimensions still meet or exceed the slot's pixel dimensions** — for example, a 1500×1000 slot selects the `scale_1080` file (1624×1080) rather than the larger `scale_1712` or `scale_2160` files. This reduces GPU scaling load at runtime: the video is decoded at a resolution close to how it will be drawn rather than at a much higher resolution that gets scaled down in real time. All scale variants of the same logical video are treated as a single entry in the available pool, so the same source content cannot appear more than once in one arrangement at different scales.

When `false`, every row in `installation.csv` is treated as an independent video and the `width`/`height` columns are ignored for selection purposes. (default = false)

> **Requires:** `installation.csv` must have `width` and `height` columns, and video filenames must include a `_scale_<digits>` segment before the `.mp4` extension (e.g. `...ct8_scale_1080.mp4`, `...ct8_scale_1712.mp4`). Videos without a `_scale_` suffix in the filename are always treated as their own unique logical video and will never be grouped with other files.

**RATIO_ROUND_DECIMALS** = How many decimal places to keep when grouping the `ratio` column in `installation.csv`. The value is always floored, never rounded up. Videos whose ratios floor to the same value are treated as one aspect ratio for layout generation and for picking a video into a slot. `2` floors to the hundredth (`0.665` and `0.669` both become `0.66`; `0.670` stays `0.67`). `3` floors to the thousandth (`0.6659` becomes `0.665`). Allowed values are `0` through `6`; anything else logs a warning and uses `2`. Changing this changes which ratios the packer sees, so cached arrangements are regenerated. (default = 2)

### CONTROLS

These are keyboard shortcuts, listed as comments in `system_config.txt`. They are not settings.

**s**: export image
**r**: regenerate layout

### AUDIO

Each arrangement plays one audio file tied to its key video. The app reads the key video's `cluster_no` value from `installation.csv`, then searches `AUDIO_PATH/stereo` or `AUDIO_PATH/quad` (depending on `AUDIO_SURROUND`) for any file whose name contains that string. The first match is played looping for the duration of the arrangement. If no matching file is found, the arrangement plays silently.

During a transition, the current audio fades out at the start of the visual fade, and the new audio fades in from silence once the screen is black.

**AUDIO_SURROUND** = Options: [true, false] Controls both the audio file subfolder and the playback mode. When `true`, the app reads from `AUDIO_PATH/quad` and copies file channels onto device outputs using `AUDIO_CHANNEL_MAP` (or straight through if the map is empty), opening the mixer's link to that device at the device's real channel count. This is required because the mixer otherwise downmixes to stereo. A Scarlett 4i4 reports 6 channels (analog outputs 1–4 plus loopback 5–6); the four file channels land on analog 1–4 and the loopback pair stays silent. The file is resampled to the device sample rate. The device must report at least 4 channels, or the app logs an error and does not play that file. A file with fewer than 4 channels falls back to its native format. When `false`, the app reads from `AUDIO_PATH/stereo` and audio plays in the file's native stereo (or mono) format. (default = false)

**AUDIO_FADE_DURATION** = Duration in seconds for the audio fade in and fade out during a transition. Set to `0` for an instant audio cut while the visuals still fade. (default = 1.0)

**AUDIO_CHANNEL_MAP** = Defines, for each output channel position, which **source file channel** to read from (0-based index). This lets you reorder channels without re-exporting the audio file. The number of entries should match the output channel count (2 for stereo, 4 for quad). Entries beyond the output channel count are ignored. If this setting is omitted or left empty, a pass-through identity map is used (output channel N reads from source channel N).

The quad output channel order when `AUDIO_SURROUND = true` follows the WAV/FFmpeg standard:


| Output index | Speaker     | Abbreviation |
| ------------ | ----------- | ------------ |
| 0            | Front Left  | FL           |
| 1            | Front Right | FR           |
| 2            | Back Left   | BL           |
| 3            | Back Right  | BR           |


The clockwise room cycle (FL → FR → BR → BL) maps to indices `0, 1, 3, 2`.

**Example** — swap back left and back right: `AUDIO_CHANNEL_MAP = [0, 1, 3, 2]`

**AUDIO_CHANNEL_GAINS** = Per-output-channel gain multiplier. Each value is applied to the corresponding output channel's samples at load time (not in real time), so there is no CPU overhead during playback. Values range from `0.0` (silence) to `1.0` (full). Values above `1.0` are technically valid but may clip. The number of entries should match the output channel count; entries beyond that are ignored. If omitted, all channels play at gain `1.0`.

**Example** — pull back the rear speakers slightly: `AUDIO_CHANNEL_GAINS = [1.0, 1.0, 0.8, 0.8]`

**AUDIO_DEVICE** = The exact name of the audio output device to target, as shown in **Audio MIDI Setup** (open via Spotlight → "Audio MIDI Setup"). Leave empty to use the macOS system default output device. If the named device is not found at startup, the app logs a warning and falls back to the system default without crashing. The device must be configured to the correct channel count in Audio MIDI Setup before the app starts — for quad output this means the device must be set to a 4-channel format.

> **Quad setup checklist:**
>
> 1. Connect your 4-channel interface or amplifier.
> 2. Open **Audio MIDI Setup** and confirm the device's output stream. A Scarlett 4i4 4th Gen stays at 6 channels (analog 1–4, loopback 5–6); do not try to force it to 4. Match the sample rate you want to play at (usually 48000 Hz).
> 3. Set `AUDIO_DEVICE` in `system_config.txt` to the exact device name shown (e.g. `Scarlett 4i4 4th Gen`).
> 4. Set `AUDIO_SURROUND = true` in `system_config.txt` and configure `AUDIO_CHANNEL_MAP` / `AUDIO_CHANNEL_GAINS` as needed. Map entries are device output indexes; outputs past the end of the map stay silent.
> 5. Place audio files with 4 channels (WAV/FFmpeg quad order: FL FR BL BR) in `audio/quad/`. On a successful load the log looks like `4 file ch → 6 device ch` and `surround via mixer-multichannel`.

### SECONDARY WINDOW

Generally disabled, only used in specific edge cases. The secondary window is an optional second OS window that displays live data about the current arrangement's key video. It is intended to eventually show spreadsheet-style metadata; for now it displays the key video's `cluster_no` value, updated automatically on every arrangement change.

When no qualifying key video is found for the current arrangement, the window shows `--` in place of the cluster number.

The secondary window shares a GL context with the main window and runs on the same loop — no additional threads are involved.

**SECONDARY_WINDOW_ENABLED** = Options: [true, false] When `true`, a second OS window opens alongside the main render window at startup. When `false`, no secondary window is created and the other `SECONDARY_WINDOW`_* settings are ignored. (default = false)

**SECONDARY_WINDOW_WIDTH** = Width in pixels of the secondary window. (default = 400)

**SECONDARY_WINDOW_HEIGHT** = Height in pixels of the secondary window. (default = 300)

## WINDOW CONFIG

These settings belong in the window config selected by `WINDOW_CONFIG`. Section order below matches the canonical window configs: canvas size, layout generation, transitions, select filters, layout structure, and the key video.

### FOUNDATIONAL CONFIG OPTIONS

The window config has many options. These five are the main levers. Each one is documented in full in its section below; the notes here are starting points.

`LAYOUT_PHASES` — Set to `1` while debugging and testing, so generation stays fast. Once the setup is working, raise it to about `3`–`6`. See Layout generation.

`PLACEMENT_TOP_K` — About 75% of the number of unique aspect ratios in `installation.csv`. If there are 12 aspect ratios, use `9`. If there are 8, use `6`. See Layout generation.

`PACKING_STOP_AREA` — Depends on the composition. Canvas area is `BOX_WIDTH` × `BOX_HEIGHT`. See Layout structure.


| Composition                                  | Starting value                                                   |
| -------------------------------------------- | ---------------------------------------------------------------- |
| Horizontal band                              | `BOX_HEIGHT` × width of the smallest video in `installation.csv` |
| Vertical band                                | `BOX_WIDTH` × height of the smallest video in `installation.csv` |
| 16×9 or 1×1, canvas area under 5,000,000 px² | `40000`                                                          |
| 16×9 or 1×1, canvas area over 5,000,000 px²  | `200000`                                                         |


`MAX_ITEMS` — Depends on the composition. See Layout generation.


| Composition | Starting value                                                    |
| ----------- | ----------------------------------------------------------------- |
| Horizontal  | `BOX_WIDTH` / width of the smallest video in `installation.csv`   |
| Vertical    | `BOX_HEIGHT` / height of the smallest video in `installation.csv` |
| 16×9 or 1×1 | Varies with the composition                                       |


`SELECT_MODE` — Turn this off while troubleshooting. Read Select mode carefully and check it against the `installation.csv` for this installation.

### OUTPUT

`BOX_WIDTH` and `BOX_HEIGHT` define the **master composition canvas** — the resolution used for arrangement generation, the offscreen FBO, and (in Syphon mode) the image published to QLab. They are not the same thing as the OS window size once `OUTPUT_MODE = syphon`. How that canvas is shown (a spanning window or a Syphon feed) is set in system config — see Output under System config.

**BOX_WIDTH** = Width in pixels of the render canvas. For a single display set this to its native width. For multiple side-by-side projectors or monitors, set this to the **combined** width of all displays (e.g. two 1920-wide projectors = `3840`). This is the master image QLab will receive in Syphon mode. (default = 1920)

**BOX_HEIGHT** = Height in pixels of the render canvas. For a single display set this to its native height. For side-by-side projectors that share the same height, this is just that shared height (e.g. `1080` for standard 1080p projectors). (default = 1080)

**Common configurations:**


| Layout                             | BOX_WIDTH | BOX_HEIGHT |
| ---------------------------------- | --------- | ---------- |
| Single 1920×1080 display           | 1920      | 1080       |
| Two 1920×1080, second to the right | 3840      | 1080       |
| Three 1920×1080, all to the right  | 5760      | 1080       |




### LAYOUT GENERATION

Arrangements is the term used to describe the different layouts the app generates and saves based on the aspect ratios of the videos and installation.csv file in the videos folder. For instance, in a 1000x1000px render window, one arrangement might be a 500x1000 vertical video and two 500x500 square videos. Arrangements are generated based a modified bin sorting algorithm. the config file has options for controlling how arrangements are generated and which ones are accepted as valid, but generally all valid arrangements will fill the entire window with no empty space and tile perfectly.

Arrangement generation happens with a variety of paramaters that dictate how long arrangement generation lasts for and what arrangements are considered valid. Arrangement generation happens at program start, unless there is already an arrangements file that matches all the settings and videos in the arrangements folder.

Arrangements decide which videos to pick based on two factors, scale (area in pixels), and weight (calculated per aspect ratio by how many videos in the videos folder have that specific aspect ratio).
If there are 20 videos with a 2x3 aspect ratio and 5 videos with a 1x1 aspect ratio, the 2x3 aspect ratio will have a weight 4x what the 1x1 aspect ratio will have. Both weight and scale are used to decide which videos are placed in arrangements.

How slots are allowed to expand, and how large slots break apart, is in Layout structure.

Setting order below matches the LAYOUT GENERATION block in the canonical window configs.

#### ARRANGEMENTS FINGERPRINT

When the app starts, it normally computes a fingerprint of the current `installation.csv` contents and the names and sizes of every `.mp4` in the video folder. This fingerprint is saved alongside the cached arrangement binary in the `arrangements/` folder. On the next startup, if the fingerprint no longer matches — because a video was added, removed, or swapped — the stale arrangement cache is automatically deleted and new arrangements are generated from scratch.

This is the correct behavior for a live installation, but it can be disruptive during testing: cutting a single video from the folder or tweaking the CSV will wipe all cached arrangements and force a full regeneration, even if the existing layouts are still perfectly usable.

**IGNORE_FINGERPRINT** = Options: [true, false] When `true`, the fingerprint check is skipped entirely on startup. The app scans the `arrangements/` folder for any cached arrangement file that matches the current aspect ratio and generation settings (see ARRANGEMENTS CACHE). If a matching file is found it is loaded and used directly — no fingerprint is read, compared, or written. If no matching file exists, new arrangements are generated and saved as normal (still without writing a fingerprint). Set to `false` to restore normal fingerprint-based cache invalidation. (default = false)

#### ARRANGEMENTS CACHE

On startup the app looks in `arrangements/` for a cached file whose name matches **all** of the following:

- the canvas aspect ratio (`BOX_WIDTH` / `BOX_HEIGHT`, rounded to 3 decimals)
- a hash of the generation settings: `PACKING_STOP_AREA`, `ITEM_BREAK_SCALE`, `ITEM_BREAK_CHANCE`, `BREAK_BOX_MIN_ITEMS`, `BREAK_BOX_MAX_ITEMS`, `BREAK_BOX_FILL_ATTEMPTS`, `PLACEMENT_AREA_EXPONENT`, `PLACEMENT_TOP_K`, `WEIGHT_NORMALIZATION`, `LAYOUT_MAX_ATTEMPTS`, `LAYOUT_STALE_THRESHOLD`, `LAYOUT_PHASES`, and `RATIO_ROUND_DECIMALS` (plus the hard-coded break-box coverage threshold)

Changing any of those settings means no file matches, so new arrangements are generated. The startup log prints the current hash and the values it was built from.

Arrangements in a matching file are then re-checked against the current settings: every slot must fit inside the current `BOX_WIDTH` × `BOX_HEIGHT`, the layout must not exceed `MAX_ITEMS`, it must be a perfect fill, it must stay within the current `EXPAND_RANGE` / `EXPAND_FALLBACK` tolerances, and neighbouring videos must not overflow into each other. Arrangements that fail are discarded. If none survive, new arrangements are generated.

Whenever a new set is saved, every other arrangement file for the same aspect ratio is deleted — including files made with different generation settings and files using the older naming scheme. Fingerprint files are kept. Files for other aspect ratios are not touched.

#### ARRANGEMENTS ATTEMPTS

Arrangement generation happens in a phase based system, where the program attempts to generate a certain amount of arrangements, and if they are considered valid (see Layout structure) it saves them. If it creates creates too many duplicates and stalls out it will move to the next phase, which uses a seeding system to try to fill in some different spaces.

Attempts go like this ->
generate until either **LAYOUT_MAX_ATTEMPTS** number of generations reached or a **LAYOUT_STALE_THRESHOLD** number of duplicate arrangements created, then re-seed, go to the next phase, and repeat until all phases completed.

**LAYOUT_MAX_ATTEMPTS** = This is the maximum number of generation attempts the program will try per phase (default = 50000)
**LAYOUT_STALE_THRESHOLD** = This is the maximum number of duplicates the program will allow before it skips to the next phase (default = 3000)
**LAYOUT_PHASES** = This is the number of reseeded phases the program will complete (default = 5)

#### ARRANGEMENTS ITEM PLACEMENT

Arrangement generation uses a customized bin packing algorithm. For some general info on bin packing algorithms read here: [https://en.wikipedia.org/wiki/Bin_packing_problem](https://en.wikipedia.org/wiki/Bin_packing_problem)
The algorithm starts by filling as much space as possible with the first video, creating a large video that typically goes the entire height of the window. It then fills in around this large item.

Back to the two factors of arrangement video picking (area and weight), these have the most impact on the first item placement, but are used in placing every item. The next two parameters are used to control how weight vs area are prioritized. Each video is given a score based on its area and weight, and the score decides which video is placed.

The placement score is calculated using this equation:
score = (area^**PLACEMENT_AREA_EXPONENT**) * weight

From that score, the algorithm will pick one out of the top candidates for the video to be placed in the arrangement. The number of candidates it picks from is set in **PLACEMENT_TOP_K**

**PLACEMENT_TOP_K** = Number of candidates algorithm will pick from for item placement, vastly increases number of arrangments (default = 3)

**MAX_ITEMS** = Maximum number of total video slots allowed in a layout. Any generated or cached arrangement whose total item count (top-level slots plus any nested sub-items) exceeds this value is discarded. Set to `0` to disable the limit and allow layouts of any size. (default = 0)

**PLACEMENT_AREA_EXPONENT** = This is the exponent that is used in the weighting equation, >1 favor larger area fills with less wieght (defualt 1.4)
**WEIGHT_NORMALIZATION** = Controls how video counts per aspect ratio are converted into placement weights. Options: [**raw**, **sqrt**, **equal**] (default = sqrt)

- **raw**: weight equals the raw video count. A ratio with 177 videos has 44x the weight of one with 4 videos. Use this only when your video counts are already balanced across ratios, otherwise the packer will overwhelmingly favor the most common ratio and struggle to generate valid arrangements.
- **sqrt**: weight equals the square root of the video count (e.g. 177 → 13.3, 4 → 2.0). Ratios with more videos are still preferred, but the imbalance is compressed enough that all ratios meaningfully compete during placement.
- **equal**: all ratios get weight 1.0 regardless of video count. Use this to treat all aspect ratios as equally likely candidates during layout generation.

**HEAVY_LAYOUT_ITEMS** = An arrangement with more total items than this counts as "heavy". When a heavy arrangement is on screen, the next arrangement is re-picked (up to 50 tries) until it has at most `AFTER_HEAVY_MAX_ITEMS` items, so two heavy layouts don't play back to back. This is a playback-time rule to limit decoding load; unlike `MAX_ITEMS` it never discards arrangements. If no light enough arrangement is found in 50 tries, the last pick is used. Set to `0` to disable the rule. Has no effect if it is ≥ `MAX_ITEMS`, since no arrangement can exceed `MAX_ITEMS`. (default = 6)
**AFTER_HEAVY_MAX_ITEMS** = The maximum number of items allowed in the arrangement that follows a heavy one (see `HEAVY_LAYOUT_ITEMS`). Set to `0` to disable the rule. (default = 5)



### LAYOUT TRANSITIONS

Transitions are how the app moves between arrangements. Transitions always fade: arrangement A fades down to black over `VIDEO_FADE_DURATION` seconds, then arrangement B fades up over another `VIDEO_FADE_DURATION` seconds. How long each arrangement is held is decided by the key video (see KEY VIDEO).

**VIDEO_FADE_DURATION** = The duration in seconds of each half of the visual fade — the fade down, and then again the fade up — so the full transition takes 2x this number. (Formerly `TRANSITION_DURATION_FADE`.) (default = 1)

### SELECT MODE

Select mode allows you to filter which videos are used in arrangements based on the `objects` column in `installation.csv`. The `objects` column is expected to hold a Python-style list of integer IDs, e.g. `[67]`, `[67, 95]`, or `[]` for no detected objects. You can define multiple filter options each with a probability weight, and the app randomly picks one filter at each transition. This lets you bias arrangements toward specific object classes (e.g. only show videos tagged with object `67`) or mix them at weighted probabilities.

**SELECT_MODE** = Options: [true, false] When `true`, video selection is filtered according to the `SELECT` lines below. Requires an `objects` column in the CSV — if none is found, select mode is automatically disabled. (default = false)

Matching always uses **any** mode (formerly `SELECT_EXACT_MATCH = false`): a video passes if its object list contains **at least one** of the IDs in the SELECT filter.


| SELECT     | CSV `objects` | Passes?                |
| ---------- | ------------- | ---------------------- |
| `[67]`     | `[67, 95]`    | Yes — 67 found in list |
| `[67]`     | `[95]`        | No                     |
| `[67, 95]` | `[95, 100]`   | Yes — 95 found in list |
| `[]`       | `[]`          | Yes — empty list match |
| `[*]`      | anything      | Yes — wildcard         |


**SELECT** = Defines one filter option. Format: `SELECT = [obj1, obj2, ...], weight`

- The object list is matched against the parsed `objects` column values using any-match (see above).
- Use `[*]` to allow any video regardless of its object list (equivalent to no filter).
- Use `[]` (empty brackets) to select only videos whose object list is empty (i.e. no detected objects).
- `weight` is a relative probability — a weight of `0.3` alongside two other `0.3` entries means each has a 1-in-3 chance of being picked per transition.
- Multiple `SELECT` lines are allowed; one is chosen randomly at each transition using the weights.



### LAYOUT STRUCTURE



#### ARRANGEMENTS EXPAND

Due to the nature of arranging videos with set aspect ratios, there are certain times where there aren't enough aspect ratios to generate any valid arrangements. One way we get around that is having expand options. Expand options allow each video to be expanded on any of its four edges to fill in empty spaces that the video would leave blank at its default aspect ratio. Videos are always drawn centered in their slot, so expanding any edge crops the video from its center outward — no stretching occurs.

For example, if a 1:1 video is placed into a 100x110px slot and `expandBottom = 0.1`, the algorithm allows the video to expand downward by up to 10% of its height (10px), filling the 10px gap at the bottom. The video is drawn as a 110x110 frame centered in the slot, with 5px cropped from the top and bottom.

Expand values are defined per **aspect ratio range** using `EXPAND_RANGE`, so portrait videos, square videos, and landscape videos can all have different tolerances. A fallback applies to any ratio not matched by a range.

**EXPAND_RANGE** = Defines directional expand allowances for a range of aspect ratios. Format:

```
EXPAND_RANGE = [minRatio, maxRatio, expandTop, expandRight, expandBottom, expandLeft]
```

- `minRatio` / `maxRatio`: the inclusive aspect ratio range (width/height, e.g. 0.667 = portrait, 1.5 = landscape)
- `expandTop` / `expandRight` / `expandBottom` / `expandLeft`: how much each edge is allowed to stretch as a fraction of the item's size (e.g. 0.1 = up to 10%)
- Multiple `EXPAND_RANGE` lines are allowed. **First match wins.** If two ranges overlap, a warning is logged.

**EXPAND_FALLBACK** = Directional expand values used for any ratio not matched by any `EXPAND_RANGE`. Format:

```
EXPAND_FALLBACK = [top, right, bottom, left]
```

Arrangements that violate the expand tolerances are always rejected: each slot's actual pixel aspect ratio is checked independently against the horizontal tolerance (`expandLeft + expandRight`) and the vertical tolerance (`expandTop + expandBottom`), and both must pass. Only perfect fills (no empty space anywhere in the layout) are accepted. Both checks run at generation time and when loading cached arrangements on startup. (Formerly `ASPECT_EXPAND_FILTER = true` and `GAP_FILTER_THRESHOLD = 0`.)

**PACKING_STOP_AREA** = The bin packing algorithm stops adding items to the layout when the largest item that could still fit would be smaller than this area (pixels²). This prevents the layout from being filled with extremely tiny video slots. For example, at `40000` the algorithm stops when no item larger than roughly 200×200px can fit. (default = 40000)

#### BREAK BOX

The Break Box system allows a single large slot to be replaced during layout generation by a group of smaller slots that together cover the same area. Unlike nesting, the sub-items become full members of the top-level layout rather than an inner sub-layer. Only one break is allowed per layout.

**MAIN_BIN_FILL_CHANCE** = Probability (0.0–1.0) that the very first item placed is allowed to match the canvas's own aspect ratio, which fills the entire canvas with one video. When the roll fails, the first item is forbidden from matching the canvas ratio so the layout contains at least two videos. Set to `1` for a guaranteed single-video full-canvas layout ("1×1 mode"); set to `0` to always require at least two videos. (default = 0.05)

**ITEM_BREAK_SCALE** = The minimum fraction of total canvas area an item must cover to be eligible for breaking into sub-items. For example, `0.35` means only items occupying ≥ 35% of the canvas can break. Small items placed in corners are never eligible. (default = 0.35)

**ITEM_BREAK_CHANCE** = When an item is eligible to break (meets the `ITEM_BREAK_SCALE` threshold), this is the probability (0.0–1.0) that the break actually happens. `0.5` = 50% chance. (default = 0.5)

**BREAK_BOX_MIN_ITEMS** = The minimum number of sub-items a break must produce to be accepted. The algorithm will not keep a break result that yields fewer items than this. (default = 1)

**BREAK_BOX_MAX_ITEMS** = The maximum number of sub-items a break can produce. The actual target count is chosen randomly between `BREAK_BOX_MIN_ITEMS` and `BREAK_BOX_MAX_ITEMS` for each break attempt. (default = 4)

**BREAK_BOX_FILL_ATTEMPTS** = How many times the algorithm will try to fill the break box at the current target item count before stepping down by one and trying with one fewer sub-item. If no valid arrangement is found at count N after this many tries it attempts N-1, then N-2, and so on down to `BREAK_BOX_MIN_ITEMS`. (default = 5)

For a break to be accepted, the sub-items must together cover at least 99% of the original slot's area — essentially no visible gaps inside the break box. (Formerly `BREAK_BOX_COVERAGE_THRESHOLD = 0.99`.)

### KEY VIDEO

The key video is the longest-playing video in an arrangement. Key video mode is always on: the layout transition fires when the key video's full duration has elapsed, so the arrangement is held for exactly as long as its longest video plays. If no video meets `KEY_VIDEO_MIN_LENGTH`, the app falls back to holding the arrangement for a random 5–13 seconds.

**KEY_VIDEO_MIN_LENGTH** = The minimum duration in seconds a video must have to be considered the key video. For example, setting this to `30` means only videos 30 seconds or longer can be the key video. Set to `0` to allow any video to qualify. (default = 20)

## HARD-CODED SETTINGS (*DEPRECATED*)

The following options used to live in config.txt but have been deprecated. They are now fixed in code (`BinSorterConfig` in `src/ConfigLoader.h`) and are ignored if they appear in either config file. To change one, edit the constant and rebuild.


| Former option                       | Fixed value | Behavior                                                                                       |
| ----------------------------------- | ----------- | ---------------------------------------------------------------------------------------------- |
| `WINDOW_X` / `WINDOW_Y`             | `0` / `0`   | The window (spanning window or Syphon preview) always opens at the primary display's top-left. |
| `VIDEO_LOOP`                        | `true`      | Videos loop for the life of the arrangement instead of being swapped when they finish.         |
| `TRANSITION_TYPE`                   | `fade`      | Arrangements always fade to black and back up. See `VIDEO_FADE_DURATION`.                      |
| `TRANSITION_DURATION_JUMP_TO_BLACK` | `0.5`       | Unused, since the transition type is always fade.                                              |
| `TRANSITION_TIMER_MIN` / `MAX`      | `5` / `13`  | Random hold range in seconds, used only when no video qualifies as the key video.              |
| `KEY_VIDEO`                         | `true`      | Key video mode is always on.                                                                   |
| `SELECT_EXACT_MATCH`                | `false`     | `SELECT` filters always use "any" matching.                                                    |
| `GAP_FILTER_THRESHOLD`              | `0`         | Only perfect-fill arrangements (no empty space) are accepted.                                  |
| `ASPECT_EXPAND_FILTER`              | `true`      | Arrangements whose slots exceed the expand tolerances are rejected.                            |
| `NESTING_LAYERS`                    | `0`         | Nesting is disabled and is not part of arrangement file names.                                 |
| `NESTED_MIN_SPACE_THRESHOLD`        | `0`         | Unused, since nesting is disabled.                                                             |
| `BREAK_BOX_COVERAGE_THRESHOLD`      | `0.99`      | Break-box sub-items must cover at least 99% of the original slot.                              |


`TRANSITION_DURATION_FADE` was renamed to `VIDEO_FADE_DURATION` and is still configurable.