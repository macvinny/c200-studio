# C200 Studio

C200 Studio is a local Qt Quick utility for the Anker PowerConf C200 on Omarchy. Qt Multimedia supplies live video. V4L2 handles standard controls, and the pinned C200 library handles supported vendor controls. The app has no accounts, server, recording, or background service. The owner decides product scope. Choose the smallest implementation that satisfies it.

## Project map

- `src/Main.qml` owns the window, tabs, preview, and shortcuts. `src/CameraControlRow.qml` owns control presentation and editing.
- `src/backend.*` serializes camera work, publishes confirmed state, and owns preview and undo history. `src/device.*` owns hardware discovery, validation, and readback. `src/device_reset.cpp` applies and verifies the reset against that device boundary.
- `src/theme.*` and `src/translator.*` follow the live desktop palette and language. Update `src/i18n/` when changing translatable text.
- `vendor/c200/` holds the pinned upstream C sources. See the [README](README.md) for provenance, build commands, and hardware behavior.
- `tests/` has camera, desktop integration, and window suites. The `C200_STUDIO_TEST_CAMERA`, `C200_STUDIO_TEST_WRITE`, and `C200_STUDIO_TEST_RESET` switches opt into real-camera tests. The `OMARCHY_LOOK_*` variables are the Omarchy offscreen screenshot interface.

## Code style

- Aim for 4–20 lines per function and under 500 lines per authored source file. Split at a clear responsibility. Small accessors and cohesive tests or algorithms can be shorter or longer.
- Give each function one job and each module one responsibility. Use early returns and aim for at most two levels of control-flow nesting. Extract repeated behavior with the same contract.
- Choose specific, easy-to-search names. Prefer typed C++ and QML properties and function signatures. Use variant data only where the Qt boundary requires it. Validate inputs at that boundary.
- Where diagnostics report invalid input, include the offending value and the expected type, range, or shape when disclosure is safe. Translate messages shown to users.
- Inject dependencies by constructor or parameter where substitution matters. Keep the V4L2 and vendor library boundary in `device.*`. Add a dependency only when the platform and current dependencies cannot serve the requirement cleanly.
- Match the surrounding formatting. Use clang-format for isolated C/C++ edits and qmlformat for QML when they preserve the file's existing style. Keep unrelated formatting out of functional changes.

## Comments and documentation

- Preserve comments that still explain intent, provenance, or a constraint. Update them with the code. Explain why a decision exists and link the upstream issue or commit when one prompted it.
- Document public interfaces whose contract is not apparent from their names. Give an example when it clarifies how to call an interface or run a procedure.
- Keep this guide current when architecture, supported workflows, or recurring pitfalls change. Put user-facing operations in the README and link to them here. Keep CLAUDE.md pointed at this guide.
- Keep each commit independently buildable and tested. Refactor when duplication or coupling appears in the changed area. Use focused commits for behavior, tests, and their supporting documentation.

## Interface and performance

- Use Qt Quick Controls and Omarchy's live palette and language. Align visible edges and baseline spacing in the layout. Verify long labels, keyboard focus, and right-to-left mirroring at the minimum window size.
- Keep tabs, preview, and action buttons stable between UI states. Use native transitions only where they explain a state change. Preserve immediate response to input.
- Reuse mounted views for the small, fixed set of camera tabs. Tab navigation presents the latest confirmed snapshot. Serialize camera writes off the GUI thread. While an individual edit is pending, keep the other controls and preview active. Refresh the edited control and its dependencies. Use a full read for reset, undo, redo, device changes, and preview retry.
- Measure the interaction before introducing caches, animation, or a new runtime. Distinguish user-visible responsiveness from worker duration. Keep before and after fixtures comparable.
- References for design and performance are [Modern Web Guidance](https://github.com/GoogleChrome/modern-web-guidance), [Folio's navigation fix](https://github.com/omacom/folio/pull/307), [Folio's QML build optimization](https://github.com/omacom/folio/pull/219), and [Flea's benchmark methodology](https://github.com/thisisgm/flea#performance).

## Security and observability

- Run with desktop-user permissions. Discover the supported device, verify the opened descriptor and capabilities, and validate keys, ranges, steps, flags, and choices before writing. Use the readback as the source of truth. Follow the reset contract below when adding controls or changing their order.
- Keep the camera frames in the preview. Automated screenshots display the interface without live video and cannot change camera settings. Keep network transmission, capture files, and credentials outside this utility's scope.
- Give external programs explicit argument vectors. Treat USB replies, theme files, and compositor replies as input. Bound background work and clean up resources on errors and shutdown.
- Keep routine logs quiet. If machine-readable diagnostics are needed, use structured fields or JSON with stable event names. Use plain, actionable text for people. Omit frames, secrets, and unnecessary local identifiers from diagnostics.
- Reassess the trust boundary when adding executable inputs, credentials or networking. Use least privilege and isolation where the new capability warrants it. The [Linux GUI security case study](https://akitaonrails.com/2026/11/06/adicionando-seguranca-de-verdade-nos-seus-apps-gui-linux-vibecoded/) illustrates this approach for an app that handles banking data.

## Tests

- Run `bin/test` for the full offscreen suite. Add coverage for new behavior and a regression that fails before every bug fix. Test observable contracts through callers when that gives stronger coverage.
- Keep tests fast, independent, repeatable, self-validating, and timely. Use named fakes at I/O boundaries and temporary directories for filesystem fixtures. Avoid wall-clock thresholds for UI behavior when an invariant can detect the same regression.
- For UI changes, use the actual QML window in QtTest and exercise keyboard and pointer entry points. Use `omarchy agent look app` to inspect geometry and theme contrast. Keep physical USB, preview and write tests opt-in, and restore any values changed by a hardware test.

For a connected camera, run `C200_STUDIO_TEST_CAMERA=1 C200_STUDIO_TEST_WRITE=1 bin/test` to check preview, recovery, and camera writes. Run `C200_STUDIO_TEST_RESET=1 bin/test -R camera_tests` to check the reset. Each test restores the settings it changes.

## Camera defaults

Restore the driver-reported defaults for standard V4L2 controls. Restore automatic modes first and leave their dependent values to the camera. Clear horizontal flip when the camera exposes it for writing. Apply the verified 78° field of view last because it sets zoom. Finish with a readback and report defaults that could not be confirmed. Preserve controls whose defaults are unknown.

The device reports HDR (called Optimize Brightness in AnkerWork) as always enabled, so the app omits it ([Debian #1147304](https://bugs.debian.org/1147304)). The app also omits Hue because changes produced no repeatable difference in the C200 preview. Keep the vendored C200 source files aligned with the pinned MIT-licensed upstream linked in the README.

## Release

1. Bump `VERSION` and commit the changes. It sets the app and package versions. Push an annotated tag matching `VERSION` with a `v` prefix.
2. Wait for the tag's **Test Arch package** workflow. Download its `arch-x86_64` artifact into a fresh release directory with `gh run download <run-id> -n arch-x86_64 -D <directory>`. Use the CI artifact for releases so the archive contains the tagged code and package metadata from a clean build.
3. In the download directory, run `sha256sum -c SHA256SUMS`. Check both `.BUILDINFO` and `.PKGINFO` with `bsdtar -xOf c200-studio-x86_64.pkg.tar.zst .BUILDINFO .PKGINFO`. From the checkout, publish with `gh release create <tag> --verify-tag --title <version> --generate-notes <directory>/c200-studio-x86_64.pkg.tar.zst <directory>/SHA256SUMS`. Confirm the README download URL resolves to the uploaded asset.

For local package testing, run `bin/package` on up-to-date Arch x86_64 with `base-devel`, CMake, Qt 6 Base, Declarative, Multimedia, Multimedia FFmpeg, SVG, and Wayland. It runs the offscreen tests and writes the package and checksum to `dist/`.
