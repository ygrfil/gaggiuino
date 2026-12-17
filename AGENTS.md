# DOX framework

- DOX is highly performant AGENTS.md hierarchy installed here
- Agent must follow DOX instructions across any edits

## Core Contract

- AGENTS.md files are binding work contracts for their subtrees
- Work products, source materials, instructions, records, assets, and durable docs must stay understandable from the nearest applicable AGENTS.md plus every parent AGENTS.md above it

## Read Before Editing

1. Read the root AGENTS.md
2. Identify every file or folder you expect to touch
3. Walk from the repository root to each target path
4. Read every AGENTS.md found along each route
5. If a parent AGENTS.md lists a child AGENTS.md whose scope contains the path, read that child and continue from there
6. Use the nearest AGENTS.md as the local contract and parent docs for repo-wide rules
7. If docs conflict, the closer doc controls local work details, but no child doc may weaken DOX

Do not rely on memory. Re-read the applicable DOX chain in the current session before editing.

## Update After Editing

Every meaningful change requires a DOX pass before the task is done.

Update the closest owning AGENTS.md when a change affects:

- purpose, scope, ownership, or responsibilities
- durable structure, contracts, workflows, or operating rules
- required inputs, outputs, permissions, constraints, side effects, or artifacts
- user preferences about behavior, communication, process, organization, or quality
- AGENTS.md creation, deletion, move, rename, or index contents

Update parent docs when parent-level structure, ownership, workflow, or child index changes. Update child docs when parent changes alter local rules. Remove stale or contradictory text immediately. Small edits that do not change behavior or contracts may leave docs unchanged, but the DOX pass still must happen.

## Hierarchy

- Root AGENTS.md is the DOX rail: project-wide instructions, global preferences, durable workflow rules, and the top-level Child DOX Index
- Child AGENTS.md files own domain-specific instructions and their own Child DOX Index
- Each parent explains what its direct children cover and what stays owned by the parent
- The closer a doc is to the work, the more specific and practical it must be

## Child Doc Shape

- Create a child AGENTS.md when a folder becomes a durable boundary with its own purpose, rules, responsibilities, workflow, materials, or quality standards
- Work Guidance must reflect the current standards of the project or user instructions; if there are no specific standards or instructions yet, leave it empty
- Verification must reflect an existing check; if no verification framework exists yet, leave it empty and update it when one exists

Default section order:
- Purpose
- Ownership
- Local Contracts
- Work Guidance
- Verification
- Child DOX Index

## Style

- Keep docs concise, current, and operational
- Document stable contracts, not diary entries
- Put broad rules in parent docs and concrete details in child docs
- Prefer direct bullets with explicit names
- Do not duplicate rules across many files unless each scope needs a local version
- Delete stale notes instead of explaining history
- Trim obvious statements, repeated rules, misplaced detail, and warnings for risks that no longer exist

## Closeout

1. Re-check changed paths against the DOX chain
2. Update nearest owning docs and any affected parents or children
3. Refresh every affected Child DOX Index
4. Remove stale or contradictory text
5. Run existing verification when relevant
6. Report any docs intentionally left unchanged and why

## User Preferences

When the user requests a durable behavior change, record it here or in the relevant child AGENTS.md

- Use the latest stable versions of dependencies, libraries, frameworks, and tools when making dependency or tooling changes.
- Prefer actively maintained technologies and avoid deprecated APIs or legacy approaches unless project constraints require them.
- When adding features or improvements, do not add, tighten or restore firmware validation checks, timeouts or lockouts unless the owner explicitly requests that change. This includes ADC count range rejection and stopping outputs after 250 ms without a fresh pressure reading. Preserve existing baseline protections.
- Preserve Gen 2 signed ADC acceptance, Kalman filtering, I²C retries through repeated transfer errors and startup fill completion.
- Keep manual shot stopping on all five profiles. Preserve programmed phases and the no-scales weight estimate without enabling automatic weight stops by default. Keep the owner's dose, brew temperatures and calibration when correcting profile settings.
- Continue from the latest requested operating image and preserve its settings and original touchscreen. The owner-confirmed rollback is `Blackpill-Gen2-pressure-c59cb2d7.bin` (SHA-256 `c59cb2d728b381f4f36bf46b02de94b21c75a6ec8e3f3a068f7799a6534aff0e`). Keep this reference unchanged. Add only requested changes, retain the original touchscreen unless requested, identify builds by SHA-256 and compare startup, pressure ADC and boiler fill with this baseline.
- For display-only fixes, verify the baseline against the owner's working binary and keep the build separate from unrelated firmware changes. Limit changes to displayed values and compare startup and fill behavior with the baseline.

## Mac firmware updater

- The updater can live anywhere. It reads firmware from the project at `~/Documents/Codex/gaggiuino` or the project folder specified by `GAGGIUINO_DIR`.

- Double-click `Update-Gaggiuino.command` to choose an ST-Link image by local file creation time and SHA-256. Type `FLASH` to program, verify and reset. Use `Q` to preview without programming.
- Save new Blackpill releases as `.pio/Blackpill-Gen2-<hash>.bin`. The menu includes legacy `firmware-*` and `before-adc-*` binaries and falls back to the tracked rollback if its local copy is missing. Keep full flash backups out of these patterns.

## Child DOX Index

- `.github/AGENTS.md` - GitHub metadata, issue templates, CODEOWNERS, and workflow definitions.
- `images/AGENTS.md` - repository image assets used by README/docs and UI surfaces.
- `lcd-hmi/AGENTS.md` - editable Nextion/TJC HMI source files.
- `lib/AGENTS.md` - shared PlatformIO libraries; delegates common controller/protocol code to `lib/Common/AGENTS.md`.
- `scales-calibration/AGENTS.md` - standalone scale calibration sketch and display binaries.
- `scripts/AGENTS.md` - PlatformIO helpers, SD/filesystem packaging and Mac USB log capture.
- `src/AGENTS.md` - primary STM32 Blackpill firmware and isolated bench diagnostics, with domain folders delegated to child DOX files.
- `test/AGENTS.md` - native Unity tests, operating-loop replay, test helpers and the offline Gen 2 pressure and fill comparison.
- `test-lib/AGENTS.md` - mocked Arduino and hardware libraries used by native tests.
- `uart-esp/AGENTS.md` - standalone ESP UART diagnostic sketch.
- `uart-stm/AGENTS.md` - standalone STM UART diagnostic sketch.
- `webserver/AGENTS.md` - ESP webserver firmware and filesystem tooling; delegates source and UI folders to child DOX files.
