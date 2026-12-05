# CyUEMCPSDK 0.7.3

This update enables embedded Code Mode and the documentation index in the Unreal Editor preset. No options file is needed to expose `cy_tools_execute` or `cy_tools_search({view:"documentation"})`. Bodies are opened only on explicit reads. Existing explicit `sdk_options.json` choices override the preset. Builds without Code Mode keep the five-tool gateway and documentation; explicit unsupported activation still fails.

The integration retains CyMCPSDK 0.8.0, CyUI 1.3.0, policies, schemas, task ownership, cancellation and the unchanged official Chat Lab interface. The owning plugin remains a single isolated Editor module when embedded. [Configuration](SDK080.md)

## Local validation and packages

Native suites passed: Windows 23, Linux 24, Windows without Code Mode 21. The added default-preset case tests actual HTTP/stdio calls, readable lazy documentation and the embedded API chain. Documentation checks preserve 44 pages, both languages and 377 legacy anchors; 9 reader checks and the local link check pass.

Release compiler/package results are recorded in `Reports/SDK073-Matrix.json`; UE 5.3 automation results are under `Reports/SDK073-UE53-*`. Each ZIP has its own `validation.json` file inventory and the release includes SHA256SUMS.txt. All binaries are compiled and packaged locally; no GitHub Action or workflow builds these artifacts.

UE 5.0/5.1 are not installed. Linux Unreal Editor and a complete Android game were not tested. The Linux native library requires glibc 2.38+ and OpenSSL 3. Earlier portable Android Core/CodeMode results belong to the unchanged SDK adapter validation, not a new Android game release.

All eight Windows engine builds and package checks passed: 4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 and 5.8.3. UE 5.3 passed 28 test executions (1 default activation, 19 regression, 6 without Python, 1 Code Mode chain and 1 rendered Chat Lab round trip). The working validation project is restored to UE 5.3.

Every ZIP was reopened and all payloads were checked against its file inventory after final documentation synchronization. Gitleaks source, staged changes, complete Git history and archive scans found no secrets. The release tag and published assets identify the exact source commit and SHA-256 digests.
