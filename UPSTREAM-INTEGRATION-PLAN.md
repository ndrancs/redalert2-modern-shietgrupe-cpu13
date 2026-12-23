# Full Android upstream integration plan

## Objective
Continue autonomously until upstream integration is complete within verified scope, stable, and ready for device testing. Do not equate a successful build or generated hook mapping with behavioral parity.

## Repositories and baseline
- Fork: https://github.com/shietgrupe-cpu13/redalert2-modern
- Upstream: https://github.com/meastes/redalert2-modern
- Private resources: https://github.com/shietgrupe-cpu13/RA2ModernFiles

Prefer android-upstream-next; verify completeness against android-port and relevant wave branches, including wave/c1-c10-tap-assign. At the initial audit, android-upstream-next was 627 commits ahead and 8 behind upstream main; android-port was 568 ahead and 203 behind. Refresh these counts and pin exact revisions before work. Preserve a recoverable checkpoint and existing uncommitted work. Never force-push or destructively reset branches.

## 1. Upstream integration
- Fetch latest upstream commits; audit remaining differences and previously merged changes for incomplete or incorrect behavior.
- Integrate applicable fixes, features, engine improvements and optimizations. Resolve conflicts semantically, not by blindly accepting either side.
- Recover completed work from other development branches without duplicating changes. Record commit and feature disposition, including justified exclusions.
- Reconcile overlapping upstream and Android functionality without sacrificing mobile behavior.

## 2. Preserve Android functionality
Treat existing behavior as a regression contract:
- Launcher, RA2/Yuri's Revenge selection, file importer, game data and Android storage handling.
- Touch controls and gesture settings, tap-and-drag selection, camera panning, pinch zoom, mobile/PC modes.
- C1–C10 corrected assignment and recall behavior; scrollable, movable, collapsible shortcut rails.
- Existing HUD, settings and customization.
- Ares/Phobos compatibility, mod discovery/loading, resource aliases and map detection.
- Crash reporting, shared diagnostics, FPS monitoring and performance improvements.
- CI workflows, signing compatibility and private artifact infrastructure.
Do not remove or replace these features to make upstream compilation pass.

## 3. Finish incomplete implementations
Audit existing plans, progress reports, hook mappings, TODOs, unsupported features, temporary workarounds and development branches. Continue implementing and validating missing behavior, especially Ares and Phobos compatibility. Respect applicable licenses; keep restricted resources private. Do not count mappings, stubs, placeholders or compilation success as completed behavior. Maintain an evidence-backed feature ledger with implemented, tested, blocked and unsupported statuses.

## 4. Validation and regression gates
- Native Android ARM64 compilation.
- RA2 and Yuri's Revenge startup, launcher, game selection and file importing.
- Vanilla and supported modded skirmishes; campaigns, AI, combat, production and harvesting.
- Touch controls, C1–C10, HUD and shortcut rails.
- Mod loading and engine compatibility.
- Rendering, audio, performance, memory usage and stability.
- Save/load and existing user data preservation.
Distinguish automated tests, host tests, actual Android device tests and unverified functionality. Compare against the previous working build where feasible. Fix regressions and rerun relevant gates. Record test commands, results and evidence. Never claim physical testing that did not occur.

## 5. Autonomous execution
Continue through actionable implementation, failures and regressions without repeatedly requesting confirmation. Do not stop at an audit, plan, mapping or successful compilation. Use the existing CI Watch Guard workflow, keep local workspaces/build outputs on E: and create focused commits. Preserve recoverable checkpoints; do not expose secrets or private resources. If a genuine external blocker prevents a test, document it and proceed with independent work.

## 6. Build and delivery
After actionable integration work and available validation gates pass:
- Produce a new signed Android ARM64 testing APK.
- Preserve package identity and signing compatibility for an in-place update without data loss.
- Verify the final GitHub Actions run and exact tested commit/artifact correspondence.
- Deliver APK, SHA-256, build number, commit SHA, changelog, test results and remaining limitations through existing private artifact infrastructure.
- Provide a concise physical-device test checklist for anything not verified.
Do not claim full integration beyond the evidence. If a gate fails, fix it or clearly label the build experimental and report the blocker rather than claiming completion.
