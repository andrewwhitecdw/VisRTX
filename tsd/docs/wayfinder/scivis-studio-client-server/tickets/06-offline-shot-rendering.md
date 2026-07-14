---
name: offline-shot-rendering
title: Decide how server-side shot rendering is driven and delivered
label: wayfinder:grilling
status: open
assignee:
blocked-by: [05-project-operation-protocol.md]
---

## Question

Final-quality shot rendering (`RenderShot` / `renderActiveShotToFrames`, driven today by
`renderActiveShot()` in the app and by `scivisStudioRenderShot` offline) now runs on the
server. How is it driven from the client and how are results delivered?

Sub-questions to resolve:
- Protocol shape: start/cancel a shot render, progress reporting per frame, completion
  and failure notification.
- Does interactive rendering pause during a shot render, or do they share the device?
- Where frames land (server-side output directory per the file-access decision) and
  whether/how the client previews or retrieves them.
- Does the standalone `scivisStudioRenderShot` CLI stay a purely local tool, become a
  server mode, or both?

Key code: `apps/interactive/scivisStudio/RenderShot.*`, `RenderShotCLI.*`,
`scivisStudioRenderShot.cpp`, `src/tsd/app` (`renderAnimationSequence`).
