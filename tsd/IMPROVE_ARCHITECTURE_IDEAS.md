# IMPROVE_ARCHITECTURE_IDEAS

This document summarizes candidate deepening opportunities found while exploring `tsd_scene`, `tsd_rendering`, `tsd_app`, and several application callers.

## Notes

- No `CONTEXT.md` or ADR directory was found under `tsd/` during this pass.
- Domain vocabulary therefore follows the repository’s existing language: `Scene`, `Layer`, `RenderIndex`, `ImagePipeline`, camera path, ANARI device, offline render sequence.
- Architectural vocabulary follows the skill glossary: **Module**, **Interface**, **Implementation**, **Depth**, **Seam**, **Adapter**, **Leverage**, **Locality**.

---

## 1. Deepen render setup into one render-session Module

**Files**
- `src/tsd/app/renderAnimationSequence.cpp`
- `src/tsd/ui/imgui/windows/CameraPoses.cpp`
- `src/tsd/ui/imgui/windows/Viewport.cpp`
- `src/tsd/ui/imgui/windows/MultiDeviceViewport.cpp`
- `apps/tools/tsdRender.cpp`
- `apps/interactive/network/server/RenderServer.cpp`
- `apps/interactive/network/mpiServer/DistributedRenderServer.cpp`
- `src/tsd/app/ANARIDeviceManager.*`

**Problem**
- Many Adapters repeat the same Implementation pattern:
  - load ANARI device
  - acquire `RenderIndex`
  - create camera
  - create renderer
  - wire `ImagePipeline`
  - enable AOV channels
  - release everything in the correct order
- The current Interface is shallow because each caller must understand almost the whole lifecycle.
- The deletion test is strong: deleting a render-session Module would cause the same complexity to reappear across many callers, which is already happening.

**Solution**
- Introduce one deep Module that owns the lifecycle of:
  - ANARI device
  - `RenderIndex`
  - renderer
  - camera
  - `ImagePipeline`
- Keep viewport, offline rendering, camera-path rendering, and network rendering as Adapters over that Seam.

**Benefits**
- **Locality:** render lifecycle bugs move into one place.
- **Leverage:** callers learn a much smaller Interface.
- **Tests:** lifecycle behavior can be tested directly through one Interface instead of indirectly through many apps.

---

## 2. Deepen `Context` from a public data bag into workflow Modules

**Files**
- `src/tsd/app/Context.h`
- `src/tsd/app/Context.cpp`
- heavy callers, including:
  - `src/tsd/ui/imgui/windows/LayerTree.cpp`
  - `src/tsd/ui/imgui/windows/Viewport.cpp`
  - `src/tsd/ui/imgui/windows/CameraPoses.cpp`
  - `src/tsd/ui/imgui/windows/BaseViewport.cpp`
  - `src/tsd/ui/imgui/windows/DatabaseEditor.cpp`
  - `src/tsd/ui/imgui/windows/ObjectEditor.cpp`
  - `src/tsd/ui/imgui/modals/AppSettingsDialog.cpp`

**Problem**
- `Context` exposes most of its Implementation directly through nested public state:
  - `commandLine`
  - `tsd`
  - `anari`
  - `view`
  - `offline`
- Many Adapters reach through the Seam and mutate nested state directly.
- This makes the Interface shallow and spreads invariants across UI code.

**Solution**
- Keep `Context` as a composition Module, but move behavior behind deeper Modules aligned with existing concepts:
  - selection
  - camera poses / camera path
  - offline render settings / offline render sequence
  - scene loading/import state
- Let UI windows act as Adapters over those Modules rather than over raw nested state.

**Benefits**
- **Locality:** selection and camera-path rules stop leaking across windows.
- **Leverage:** callers no longer need to learn the full application state layout.
- **Tests:** headless tests can target workflow Interfaces directly.

---

## 3. Deepen ANARI object-type dispatch into an object-kind Module

**Files**
- `src/tsd/scene/Scene.cpp`
- `src/tsd/scene/Object.cpp`
- `src/tsd/scene/AnariHandleCache.cpp`
- `src/tsd/io/serialization/serialization_datatree.cpp`

**Problem**
- The same ANARI object-type switch matrix appears in multiple Implementations:
  - object creation
  - object lookup
  - object removal
  - object counting
  - clone destination selection
  - handle caching
  - serialization
- This hurts navigability and weakens Locality.
- A change to object-kind handling requires edits in many Modules.

**Solution**
- Introduce a deep internal Module that owns type-to-pool knowledge and common traversal logic across object kinds.
- Make `Scene`, `AnariHandleCache`, and serialization use that Module rather than each carrying their own switch matrix.

**Benefits**
- **Locality:** object-kind behavior is updated in one place.
- **Leverage:** shared logic pays back across cleanup, cloning, serialization, and handle caching.
- **Tests:** one test surface can verify the object-kind matrix more completely.

---

## 4. Deepen scene mutation signaling into a scene-change Module

**Files**
- `src/tsd/scene/UpdateDelegate.hpp`
- `src/tsd/scene/UpdateDelegate.cpp`
- `src/tsd/scene/Scene.cpp`
- `src/tsd/scene/Object.cpp`
- `src/tsd/rendering/index/RenderIndex*.{hpp,cpp}`
- `apps/interactive/network/client/NetworkUpdateDelegate.*`
- `src/tsd/ui/imgui/windows/MultiDeviceViewport.*`

**Problem**
- `BaseUpdateDelegate` has a wide Interface with many signals.
- Several Adapters implement many no-ops or warning-only methods.
- Ordering and batching knowledge is spread across emitters and consumers.
- The Interface is shallow because adapters must understand a large event matrix.

**Solution**
- Replace or wrap the wide signal matrix with a deeper scene-change Module that groups changes into fewer, higher-leverage change records or batches.
- Rendering and networking remain Adapters at that Seam.

**Benefits**
- **Locality:** batching and ordering semantics live in one Implementation.
- **Leverage:** each Adapter learns a smaller Interface.
- **Tests:** easier to verify scene-change outputs than many independent signal callbacks.

---

## 5. Deepen command-line import parsing into an import-plan Module

**Files**
- `src/tsd/app/Context.cpp`
- `src/tsd/app/Context.h`
- `src/tsd/io/importers.hpp`
- callers in `apps/interactive/*` and `apps/tools/tsdOffline.cpp`

**Problem**
- `Context::parseCommandLine()` is a long flag-driven Implementation with implicit state transitions.
- It mixes concerns such as:
  - importer selection
  - layer targeting
  - animation sequence grouping
  - VTU property handling
  - state-file fallback
- It also encodes meaning into strings such as `file;layer;property`.
- The current Interface is shallow because the real invariants live inside one long parser.

**Solution**
- Introduce a deep import-plan Module that parses argv into explicit import requests.
- Let `Context` act as an Adapter that applies that plan to `Scene` and `AnimationManager`.

**Benefits**
- **Locality:** CLI/import rules live in one place.
- **Leverage:** all tools using import routing get the same consistent Interface.
- **Tests:** parser behavior can be tested directly without booting a full app.

---

## Suggested next step

Pick one candidate and explore its target Interface in more detail before implementing. The strongest candidate from this pass is:

1. **render-session Module**

It has the clearest deletion-test win, touches many call sites, and should improve both testability and AI navigability quickly.
