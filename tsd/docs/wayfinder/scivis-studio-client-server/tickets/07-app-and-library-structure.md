---
name: app-and-library-structure
title: Decide app and shared-library layout for the split
label: wayfinder:grilling
status: open
assignee:
blocked-by: [01-frontend-state-mirror.md, 03-transport-and-session-model.md]
---

## Question

Where do the server and client live in the repo, and what code is factored into shared
libraries?

Sub-questions to resolve:
- App layout: e.g. `apps/interactive/scivisStudio/{server,client}` vs. sibling apps —
  and what happens to the existing monolithic `scivisStudio` app during the transition
  (it keeps working until the loopback mode replaces it, per the deferred-modes
  constraint).
- What moves where: `ProjectContext` and friends become server-side — do they move into
  a library (e.g. `src/tsd/...` or a `scivisStudioCore` lib) shared with the current
  monolithic app so there's one implementation?
- Where the Studio message definitions live (shared protocol library used by both
  ends, analogous to `RenderSession.hpp` but properly libified).
- Build flags: relationship to `TSD_USE_NETWORKING`, and keeping the client buildable
  without ANARI/CUDA-heavy deps if possible.

Key code: `apps/interactive/scivisStudio/CMakeLists.txt`, `src/tsd/network/`,
`apps/interactive/network/` layout as prior art.
