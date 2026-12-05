# CyUEMCPSDK documentation — assistant instructions

Read the repository's AGENTS.md, README.md and Docs/Architecture.md before changing this integration. This sidecar is not part of the human manual or search index.

The application is CyUEMCPSDK 0.7.2, embedding CyMCPSDK 0.8.0. Do not confuse these versions with CyDoc 0.2.0. The official Chat Lab UI is consumed unchanged; the Unreal host supplies capture and mutation controls. Keep Editor APIs outside Runtime modules. Never edit upstream SDK/CyUI checkouts for a documentation task.

Author English and complete French pages under `.CyDocBuild/manual/`, with identical page IDs, explicit anchors, media IDs, parent IDs and reading paths. Preserve `legacy-routes.json`, existing Docs/*.md addresses and F1's `chat-lab` route. Keep audits and generation notes under `.CyDocBuild/internal/`, outside content roots. Publish public API explanations, not raw source listings. Never use English filler to satisfy French coverage.

Use the pinned local package and workflow in `.CyDocBuild/TOOLCHAIN.md`. Rebuild generated files; do not patch DocData bundles. Distribute the complete Documentation directory beside each native Editor library. Keep this sidecar separate. No server, external Python, model download or Node.js is required to read the manual. Do not run paid generation or Unreal edits to check documentation.

CyDoc guidance at the pinned revision:
- https://github.com/MrMybal/CyDoc/blob/9837f815cdaa67e3206f68e15d04f4700f040dbf/ai/README.md
- https://github.com/MrMybal/CyDoc/blob/9837f815cdaa67e3206f68e15d04f4700f040dbf/ai/UPDATE.md
- https://github.com/MrMybal/CyDoc/blob/9837f815cdaa67e3206f68e15d04f4700f040dbf/ai/INTEGRATION.md
- https://github.com/MrMybal/CyDoc/blob/9837f815cdaa67e3206f68e15d04f4700f040dbf/ai/AUTHORING.md
