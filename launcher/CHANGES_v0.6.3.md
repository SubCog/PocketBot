# v0.6.3: Route-file detection fix

- **Fixed:** `.rt3` route files were unintentionally omitted from the recognized extension list. The launcher already visited `ultra/routes`, but files such as `0fear.rt3`, `0kelvin.rt3`, and `2fort5wf.rt3` never matched, so their maps appeared to have no routes.
- The same fix covers loose `.rt3` files in active, sibling, and custom route folders, plus `.rt3` members of PAK, PK3, and PKZ archives.
- **No route files are changed or moved.** Existing user map data, bot rosters, favorites, queues, and game configs are preserved.
- To update route statuses, extract this release and click **Scan maps**. On map names with matching `.rt3` files in `ultra/routes`, the library should report **In active mod**.
- Added regression tests for active and elsewhere `.rt3` files, archive members, mixed-case extensions, and previously unsupported extensions.

Note: Detection of a file does not verify the bot navigation quality.
