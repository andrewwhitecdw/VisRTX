---
name: file-and-data-access-model
title: Decide how the client accesses server-side files and data
label: wayfinder:grilling
status: open
assignee:
blocked-by: []
---

## Question

Dataset files (potentially huge), project directories, and archives live on the
server's filesystem — but the user drives import/open/save from the client UI. What is
the file access model?

Sub-questions to resolve:
- Does the client browse the *server's* filesystem (a remote file-browse protocol), or
  does import mean uploading data from the client machine, or both?
- Where do projects live and get saved — server-side paths only? What replaces the
  client-side SDL file dialogs in `tsd::ui::imgui::Application`?
- How do large imports report progress and failure to the client (today's
  `TaskQueue`/`showTaskModal` pattern is in-process)?
- Are render-shot outputs (frames written by `RenderShot`) retrieved by the client or
  left server-side?

Key code: `apps/interactive/scivisStudio/ProjectPersistence.*`, `DatasetIO.*`,
`src/tsd/ui/imgui/Application.h` (async file dialogs, TaskQueue), ADRs 0004/0011/0012.
