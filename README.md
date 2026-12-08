# Mosaic — C++ wallpaper collage (v0.2)

A small Qt Widgets application for building a personal wallpaper image library on Ubuntu. No Python or web frontend needed.

## Build and run (Ubuntu 24.04 or later)

```bash
sudo apt update
sudo apt install build-essential cmake qt6-base-dev libqt6sql6-sqlite qt6-image-formats-plugins
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/mosaic
```

Open the project folder in VS Code (`code .`) with the C/C++ and CMake Tools extensions, or open `CMakeLists.txt` in Qt Creator. Use the application as your normal desktop user, not root.

## First run

1. Create a collection named `Dark anime`, enter `dark, anime, horror`, tick Wallhaven and/or Openverse, and a target such as 30 for the first test. Leave independent search unchecked to request all terms together. If that returns little, try a simpler group, or enable independent search for a broader collection. The target is the total number of unique images linked to a collection, not the number of HTTP requests or images per term.
2. Select the collection and press **Fetch selected collection**. The progress bar reports stored images. Cancellation keeps completed downloads. Starting again scans results from page one and skips known URLs; it is not a persisted page cursor.
3. Alternatively create a local-only collection (untick both sources) and use **Import local images** to test offline. Choose at least as many JPEG/PNG/WebP files as your desired tile count. Imported files are copied, not moved. Minimum size is 320 × 240, maximum compressed size 20 MiB, maximum decoded dimensions 40 megapixels.
4. Choose the entire library or select one collection, set the number of tiles, dimensions and gap, and press **Generate / shuffle**. The same source is never selected twice by the catalogue in one collage.
5. Press **Save & apply GNOME wallpaper** to save a unique JPEG and set both light and dark wallpaper URIs. On non-GNOME desktops use the saved JPEG manually. This version is intended for one wallpaper canvas, not per-monitor layouts.

## Source map

- `main.cpp`: application entry point, Qt image memory limit, startup errors.
- `window.h/.cpp`: GUI controls, collection management, worker lifetime, library browser, save-folder settings and GNOME wallpaper setting.
- `database.h/.cpp`: SQLite connection per thread, schema, image validation, content-addressed storage, metadata and random selection.
- `provider.h/.cpp`: provider interface, Wallhaven and Openverse API query creation and JSON parsing.
- `fetchworker.h/.cpp`: sequential network requests inside a worker thread, cancellation, rate pacing, page iteration and local import.
- `collage.h/.cpp`: persistent-in-memory tile model, recursive binary space partitioning, crop anchors, single-tile replacement and full-resolution painting.
- `preview.h/.cpp`: mouse hit-testing, drag handling, tile selection and preview painting.
- `tests/smoke.cpp`: offline checks for database migration, deletion/blocking, crop mathematics, tile cycling and export.

Execution: `Window -> FetchWorker -> ImageProvider -> HTTP -> Database`, then `Window -> Database::paths -> Collage::generate -> Preview -> Collage::render -> gsettings`.

## Database design

Data lives at the path displayed in the GUI (usually `~/.local/share/Mosaic/`). The catalogue is `catalogue.sqlite`, with `images/` and `wallpapers/` alongside it. Back up the entire directory with the application closed; the SQLite file alone is not enough.

```text
collections  --< collection_images >--  images  --< sources
```

`collections`: name, comma-separated query, comma-separated providers, excluded keywords, desired count, independent/combined search flag. `images`: unique SHA-256 hash, relative filename, width and height. `sources`: image URL, source page, title, creator, license and license URL. `collection_images`: many-to-many relationship. Image data itself lives on disk, rather than as database BLOBs. Exact byte duplicates are linked rather than duplicated on disk; visually identical resized or re-encoded images are not detected.

## Fetching and limits

Wallhaven uses its public API, `purity=100` (SFW), all categories, and `+tag` combined search. Openverse uses a joined AND query and requests non-mature results. Wallhaven receives negative search tags; Openverse exclusions are checked locally against returned titles, tags and creator names. Neither source's content filtering guarantees that every image is appropriate. For independent searches each term gets a turn per page; this does not guarantee equal quotas. Results depend on provider tags, licensing, server limits, and available images. Wallhaven does not establish reuse rights; check original rights. Openverse licenses are preserved as reported, but verify them and respect attribution and derivative-work conditions before sharing collages. Do not use this app to scrape or mirror a provider's catalogue. Review provider terms before large fetches. The app stops the affected provider at rate limiting and does not bypass blocks or credentials. No API keys needed for this initial configuration.

- Wallhaven API: https://wallhaven.cc/help/api
- Openverse API: https://api.openverse.org/v1/

Network requests are sequential and bounded to 30 seconds, downloads to 20 MiB and API JSON to 4 MiB. Successful search requests are followed by at least two seconds of pacing; image requests by at least 250 ms after a new download. The worker owns its own Qt network manager and database connection; the GUI remains available. A target is an upper bound for internet fetching, not a promise of results. Local importing ignores the target intentionally. Failed image downloads are skipped; no automatic retry or resume token in this version.

## How the collage algorithm works

`layout()` starts with the wallpaper rectangle and the requested number of images N. If N=1, it returns the rectangle. Otherwise, divide N into two nearly equal counts. Split along the rectangle's longer dimension near the proportional position, with a random offset. Recursively partition both child rectangles. The result is exactly N non-overlapping rectangles with full canvas coverage. Inset each tile by half the gap, then choose a random library image for it. Calculate a crop matching the tile aspect ratio, initially centered and draw using Qt's smooth transform. This is a simple BSP mosaic, not an aspect-ratio-optimized packing algorithm. It can crop off faces or text. Later, score each image against each tile's aspect ratio, or implement a justified layout and saliency-aware cropping.

## Suggested development sequence

1. Verify offline import, restart persistence, and wallpaper generation.
2. Test 10–30 images from each API; compare combined and independent queries. Confirm count and cancellation, then grow collections gradually.
3. Test collection editing, exclusions, image deletion and tile editing. Add collection deletion, gallery thumbnails and favorites later.
4. Improve image selection (per-collection weighting, aspect ratio matching, perceptual hash).
5. Add a noninteractive CLI mode, systemd user timer, and multiple-monitor support.
6. Add structured logs, test fixtures and automated provider tests.

## Status

Starter implementation, not a release. The authoring environment lacks Qt6 development headers, so compilation and live network/desktop integration have not been verified there. See the source and run the local tests above. The current GUI supports one selected collection or all collections for collage generation; arbitrary multi-selection, fetch-all, scheduled rotation, persistent fetch cursors, and a third online provider are future work. It does not automatically delete old wallpapers. Image library removal is manual and global; source attribution export and a third online provider are future work.

## v0.2 — interactive editing and library controls

### Upgrade from v0.1

Close Mosaic, back up the data folder displayed in the old GUI (including images and catalogue.sqlite), and build this source tree instead. On startup, the code adds `collections.rejected`, `blocked_hashes` and `blocked_urls` if needed. Existing collections and images remain in place, and their previously selected provider remains selected. No data-folder change is needed. Keep the backup until you have verified the new version.

### Search settings

Select a collection, edit its positive keywords, comma-separated rejection keywords, or source checkboxes, then click **Save changes to selected**. **Add as new** creates another collection, with a unique name. If both Wallhaven and Openverse are checked, the worker alternates pages across provider/query combinations with a shared target count. One provider's failure does not stop the other. The providers do not have to contribute equal numbers. Exclusions only affect future online fetches; they are not retroactively applied to existing entries or local imports. Wallhaven uses its negative-tag syntax; Openverse is filtered using available metadata, not computer vision. Missing or incorrect tags can let unwanted content through. Multiword exclusions are literal phrases for local filtering; provider-side interpretations may differ.

### Image removal

**Browse / remove library images** opens a list with a preview of the selected entry. Filter the list by collection or view all images. **Remove selected image everywhere** deletes the catalogue entry, associated source records, collection links and the stored copy, never the original local import. The checked-by-default block option remembers the original URLs and SHA-256 hash in separate tables; this prevents exact re-imports and known URL downloads. Resized or re-encoded images at different URLs can still return. There is no blocklist management UI yet. If the current collage uses a deleted image, Mosaic attempts to replace that tile; if no unused readable replacement exists, it clears the unsaved collage. Already exported wallpaper JPEGs are not edited or deleted. Database changes are transactional; file deletion occurs after commit, and an error is reported if the stored file cannot be removed. Library removal is disabled during this application's active download job; do not run multiple Mosaic instances against the same catalogue.

### Edit the current collage

- Click a tile: a cyan outline indicates selection (not exported).
- Drag inside the selected image: pan the crop, limited to the image edges. The tile's rectangle does not move. Images whose aspect ratio already matches the tile have no crop travel.
- Double-click a tile or press **Cycle selected image**: select a different unused image from the library/collection originally used to generate the collage. Other tiles and crop anchors remain unchanged. The replacement starts centered. If no unused readable images remain, no change is made.
- **Reset crop** centers only the selected tile.
- **Generate / shuffle** replaces the complete layout and resets all crop anchors.

The `Tile` model holds a fixed rectangle, source file, source dimensions, normalized crop anchor, and a bounded preview image. The preview converts mouse deltas from widget coordinates to canvas coordinates, and `Collage::pan` converts those deltas into crop-anchor offsets. Both preview and export use the same `cropRect` function. Preview uses downscaled cached images for responsiveness; export rereads original files at full resolution. Current tile state is in memory only, not a saved editable project format.

### Save folder

Use **Browse…** next to Save folder to select an existing directory. Qt `QSettings` remembers it between launches. **Save wallpaper** exports a timestamped unique JPEG without changing GNOME. **Save & apply GNOME wallpaper** exports the same way and sets the desktop URI. The catalogue and downloaded originals remain in the original data directory.

### Offline checks

After installing Qt and building:

```bash
ctest --test-dir build --output-on-failure
```

The smoke test creates a temporary database, exercises the old schema migration, removes an image shared by two collections, tests blocking, checks the crop/replace logic and renders a synthetic image collage. It does not contact the internet or change the desktop. The GUI and live providers still require manual testing. This version was source-reviewed, but the build environment does not have Qt6 development packages; the CMake configure attempt stops at `find_package(Qt6)`, so neither compilation nor CTest has been verified here.
