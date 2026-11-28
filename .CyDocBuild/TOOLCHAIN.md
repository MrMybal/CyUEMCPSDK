# Documentation tooling

This workspace owns the manual's authoring and build inputs. It is not shipped with the reader.

CyDoc **0.2.0**, main revision **9837f815cdaa67e3206f68e15d04f4700f040dbf**, is supplied as `vendor/cydoc-0.2.0.tgz`. The archive was packed with `npm pack --ignore-scripts` from the clean, already built checkout at that revision, without changing it. Its package exports and declarations were inspected. `package-lock.json` records the archive integrity and generation dependencies. No registry package named cydoc is used. Node.js 22+ is required for generation only.

From this directory:

```sh
npm ci --no-audit --no-fund
npm run build
npm run check
npm run test:reader
npm run test:links
npm run stage
pwsh -File Export.ps1
```

`build` and `check` both generate a fresh export and validate bilingual and legacy address coverage. The wrapper installs the product sidecar, MIT texts and tool notices. `stage` also copies the entire export beside each existing Win64/Linux native library, where the unchanged SDK Help/F1 integration already looks for it. Native build scripts use the committed root export; they do not require Node.js or regenerate it.

`test:reader` uses a headless Chromium browser directly on file URLs, never a desktop session or HTTP content server. Set `CYDOC_BROWSER` to a Chromium executable when Edge is not installed at its default Windows path. Reports and screenshots stay under `internal/` and are not human manual pages. A browser fixture is not an Unreal Editor, Linux desktop or GitHub rendering test.

The compatibility baseline records pages, headings, code-line anchors and media IDs from both previously installed SDK manuals. Existing SDK documentation and screenshots are reused under their MIT notices, with application-specific additions. The retained screenshots depict standalone SDK controls and are labelled accordingly; they are not claimed as new Unreal screenshots.
