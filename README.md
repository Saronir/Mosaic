# Mosaic — C++ wallpaper collage (v0.1)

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

1. Create a collection named `Dark anime`, enter `dark, anime, horror`, choose Wallhaven, and a target such as 30 for the first test. Leave independent search unchecked to request all terms together. If that returns little, try a simpler group, or enable independent search for a broader collection. The target is the total number of unique images linked to a collection, not the number of HTTP requests or images per term.
2. Select the collection and press **Fetch selected collection**. The progress bar reports stored images. Cancellation keeps completed downloads. Starting again scans results from page one and skips known URLs; it is not a persisted page cursor.
3. Alternatively create a Local only collection and use **Import local images** to test offline. Choose at least as many JPEG/PNG/WebP files as your desired tile count. Imported files are copied, not moved. Minimum size is 320 × 240, maximum compressed size 20 MiB, maximum decoded dimensions 40 megapixels.
4. Choose the entire library or select one collection, set the number of tiles, dimensions and gap, and press **Generate / shuffle**. The same source is never selected twice by the catalogue in one collage.
5. Press **Apply GNOME wallpaper** to save a unique JPEG and set both light and dark wallpaper URIs. On non-GNOME desktops use the saved JPEG manually. This first version is intended for one wallpaper canvas, not per-monitor layouts.

## Source map

- `main.cpp`: application entry point, Qt image memory limit, startup errors.
- `window.h/.cpp`: GUI controls, collection management, worker lifetime, preview and GNOME wallpaper setting.
- `database.h/.cpp`: SQLite connection per thread, schema, image validation, content-addressed storage, metadata and random selection.
- `provider.h/.cpp`: provider interface, Wallhaven and Openverse API query creation and JSON parsing.
- `fetchworker.h/.cpp`: sequential network requests inside a worker thread, cancellation, rate pacing, page iteration and local import.
- `collage.h/.cpp`: recursive binary space partitioning and center-cropped painting.

Execution: `Window -> FetchWorker -> ImageProvider -> HTTP -> Database`, then `Window -> Database::paths -> Collage::render -> preview -> gsettings`.

## Database design

Data lives at the path displayed in the GUI (usually `~/.local/share/Mosaic/`). The catalogue is `catalogue.sqlite`, with `images/` and `wallpapers/` alongside it. Back up the entire directory with the application closed; the SQLite file alone is not enough.

```text
collections  --< collection_images >--  images  --< sources
```

`collections`: name, comma-separated query, provider, desired count, independent/combined search flag. `images`: unique SHA-256 hash, relative filename, width and height. `sources`: image URL, source page, title, creator, license and license URL. `collection_images`: many-to-many relationship. Image data itself lives on disk, rather than as database BLOBs. Exact byte duplicates are linked rather than duplicated on disk; visually identical resized or re-encoded images are not detected.

## Fetching and limits

Wallhaven uses its public API, `purity=100` (SFW), all categories, and `+tag` combined search. Openverse uses a joined AND query and requests non-mature results. Neither source's content filtering guarantees that every image is appropriate. For independent searches each term gets a turn per page; this does not guarantee equal quotas. Results depend on provider tags, licensing, server limits, and available images. Wallhaven does not establish reuse rights; check original rights. Openverse licenses are preserved as reported, but verify them and respect attribution and derivative-work conditions before sharing collages. Do not use this app to scrape or mirror a provider's catalogue. Review provider terms before large fetches. The app stops at rate limiting and does not bypass blocks or credentials. No API keys needed for this initial configuration.

- Wallhaven API: https://wallhaven.cc/help/api
- Openverse API: https://api.openverse.org/v1/

Network requests are sequential and bounded to 30 seconds, downloads to 20 MiB and API JSON to 4 MiB. Search requests are separated by at least two seconds; image requests by at least 250 ms after a new download. The worker owns its own Qt network manager and database connection; the GUI remains available. A target is an upper bound for internet fetching, not a promise of results. Local importing ignores the target intentionally. Failed image downloads are skipped; no automatic retry or resume token in this version.

## How the collage algorithm works

`layout()` starts with the wallpaper rectangle and the requested number of images N. If N=1, it returns the rectangle. Otherwise, divide N into two nearly equal counts. Split along the rectangle's longer dimension near the proportional position, with a random offset. Recursively partition both child rectangles. The result is exactly N non-overlapping rectangles with full canvas coverage. Inset each tile by half the gap, then choose a random library image for it. Calculate a center crop matching the tile aspect ratio and draw using Qt's smooth transform. This is a simple BSP mosaic, not an aspect-ratio-optimized packing algorithm. It can crop off faces or text. Later, score each image against each tile's aspect ratio, or implement a justified layout and saliency-aware cropping.

## Suggested development sequence

1. Verify offline import, restart persistence, and wallpaper generation.
2. Test 10–30 images from each API; compare combined and independent queries. Confirm count and cancellation, then grow collections gradually.
3. Add collection editing/deletion, gallery thumbnails and reject/favorite flags.
4. Improve image selection (per-collection weighting, aspect ratio matching, perceptual hash).
5. Add a noninteractive CLI mode, systemd user timer, and multiple-monitor support.
6. Add structured logs, test fixtures and automated provider tests.

## Status

Starter implementation, not a release. The authoring environment lacks Qt6 development headers, so compilation and live network/desktop integration have not been verified there. See the source and run the local tests above. The current GUI supports one selected collection or all collections for collage generation; arbitrary multi-selection, fetch-all, scheduled rotation, persistent fetch cursors, and a third online provider are future work. It does not automatically delete stored files or old wallpapers. There is no gallery/attribution export yet; source data is stored in SQLite.
