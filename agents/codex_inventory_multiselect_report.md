# Inventory multi-selection implementation report

Model/configuration: **gpt-6.1-sol / high**, independently confirmed by parent from the worker turn context. No delegation. Branch/worktree: `inv-multiselect`, pinned base `2bcd3d88b4b73a32f1d1ac3c8ffe1f1442eee611`. Read the full brief and owned `doc/CODING_RULES.md`; no applicable AGENTS.md exists in this worktree or its ancestors. No design-study code was imported.

Implementation commit: `9a42863f217212d3d41e8adfc263df8be254994e`.
Fixtures/render runner commit: `bf68e749348742281ef6d5284a167575fa63c3de`.
The subsequent report/coordination commit is the final delivery tip; the shared copy and final handoff record its exact READY SHA.

## Delivered behavior

- Each window owns a UUID set, range anchor and independent focus UUID. Click selects one and resets the anchor; Ctrl-click toggles and sets the anchor, including when toggling it off. Shift-click replaces the set with the inclusive visible-order range from the anchor. Ctrl+Shift-click unions that range with the current set.
- Shift+Up/Down (also Page/Home/End) extends/contracts/reverses from the stable anchor. Ctrl+Shift navigation unions the range; Ctrl+navigation moves focus without changing selection or anchor. Ctrl+A selects the complete visible-row model, including rows outside the 60-row materialisation pool. Search fields retain their own Ctrl+A and text-edit keys; a row press leaves field focus. Unsupported modifier combinations do not dispatch destructive commands.
- UUID selection and focus survive row reorder and virtual scrolling. Rows absent from a refreshed visible model are pruned. Vanished anchor/focus use deterministic surviving-selection fallback. Model insert/reorder preserves the first-visible UUID; filter/view changes intentionally reset scrolling, including a throttled later refresh.
- Right-clicking within the set retains it; right-clicking elsewhere selects that row. Plain press on an already-selected row defers collapse until release. Crossing the drag threshold retains the group, and the pressed identity survives reorder.
- Every selected row has its selected fill, focus has an accent outline, the anchor has a separate accent mark, and the status reports the selected count. The production `inventory_folder_sort_group` ordering is untouched.

## Classic action and menu integration

`InventorySelectionBridge` creates an isolated classic panel/root containing only selected UUID paths and their ancestors. It never becomes the active classic inventory panel. The observer remains uninitialised so asynchronous completion/model changes cannot retarget a pending command's selection.

Context menus project the actual classic menu, built by `LLFolderView::updateMenuOptions`: every bridge receives FIRST_SELECTED_ITEM/ITEM_IN_MULTI_SELECTION flags, followed by `groupFilterContextMenu` for whole-set wear limits. Toolbar actions, F2, Delete, Ctrl+X/C/V, and item activation dispatch those menu entries and their existing callbacks. Permission and destructive-action rules are not reconstructed.

Wear/add/remove, trash/delete, copy/cut/paste, properties and related commands use `LLInventoryAction` and the original bridge paths. Permanent purge explicitly retains `LLInventoryPanel::purgeSelectedItems()` and its UUID-snapshot confirmation. Single rename uses the existing RenameItem dialog and bridge.renameItem, rechecking the captured UUID/object/rename permission, after the existing marketplace confirmation path.

New-folder/create callbacks target the anchor and independently gate that destination through the same entry in an anchor-only classic menu. This also covers an unselected protected/Library anchor after Ctrl-toggle. Other folder callbacks resolve their target from their own snapshot rather than global LLFolderBridge::sSelf. Sharing uses the existing UUID-snapshot overload, with a nullable native-window owner and the existing RLV give gate.

Explicit action snapshots retain the classic root through marketplace/delete/file-picker callbacks and forbid unrelated-panel fallback when empty. Opt-in weak bridge operation owners retain short-lived native selection trees through asynchronous bridge callbacks without ownership cycles. Classic callers leave that owner empty. Drop notification cargo is retained through the existing callback path.

Dragging calls the real `LLFolderView::startDrag` -> `LLFolderViewModelInventory::startDrag` -> bridge startDrag/getDragSource -> `beginMultiDrag`. The classic tool carries all selected cargo to folders, avatars, world and IM. A backward-compatible inventoryDropAt hook passes the hovered row, modifiers and tooltip to existing folder bridge dragOrDrop. A refused drop over a native window remains consumed and cannot rez into the world behind it. Other window drop overrides retain their old default forwarding behavior.

The parent approved the minimal shared routing/header, Inventory-only RML, classic menu-builder, snapshot/lifetime, and projected-submenu changes in `agents/inv-multiselect-coordination.md`. Settings/meta pages and lab source were not changed.

## Validation

**PASS — seven targeted source/CPU checks:**

`python3 -I scripts/check/run.py --only inventory-multiselect --only win-macros --only newui-windows --only newui-kit --only newui-menu --only newui-names --only newui-prefs`

Final logs: `agents/inv-multiselect-artifacts/final-targeted-checks.log` and `final-inventory-check.log`. `git diff --check` passed. Parent independently passed source checks and the selection fixture.

The inventory check compiles standalone C++17 fixtures with `-Wall -Wextra -Werror -pedantic`. It covers the production UUID helper, actual InventoryWindow pointer/keyboard/drag/refresh handlers, actual classic per-item filtering and grouped wear filtering with injected bridge responses, mixed/protected Copy/Cut responses in both orders, logical submenu ancestry, the actual anchor-only create gate, delayed operation ownership after window destruction, and the actual classic root/model multi-cargo drag functions. Integration source contracts are reported separately from those executable CPU fixtures; injected responses do not claim live permission-engine testing.

**Full source suite: INTERRUPTED / INCOMPLETE.** The optional `--stage source` run entered unrelated vkclean shader compilation (temporary glslc SPIR-V); parent stopped PID147460 and descendants to avoid unrelated work and honor the build boundary. It is neither a full-suite PASS nor a full-suite FAIL. It was not rerun.

## Render artifacts and inspection

`python3 scripts/ui/inventory_multiselect_render.py` generated all eight requested native images with the existing executable read-only, forced llvmpipe, nice19, no build. The owned wrapper uses SL_CAMERA_FIXTURES (not SL_PREFS_MOCKUPS, which suppresses scale 1.5). The RML is an inert fake-name snapshot derived from the production Inventory template; no live viewer/controller is claimed.

Renderer source HEAD: `69c130ef9a4a0a7d41f5b6a046ec843062cf616c`. Its kit cpp/h sources are byte-identical to this pinned worktree. Existing executable SHA256: `15b0bbc57fecd6395f81fae6b0b71eea0f1774bccd868b6ca8e586d1c1889221` (118029568 bytes). Exact commands, timestamps and fixture hash are preserved in `agents/inv-multiselect-artifacts/render/provenance.json`. The executable was reused, not rebuilt from this branch.

All eight corrected PNGs were inspected by worker and independently by parent: system folders precede Trash/user folders, close glyph is present, three selected fills plus distinct anchor/focus marks and count are visible, and text/actions/window fit at both densities. Native window-region inspection sheets are preserved alongside full PNGs.

| Theme | Resolution | Scale | PNG |
| --- | --- | --- | --- |
| Light | 1920x1080 | 1 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-light_1920x1080_1.png) |
| Light | 1920x1080 | 1.5 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-light_1920x1080_1.5.png) |
| Light | 3840x2160 | 1 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-light_3840x2160_1.png) |
| Light | 3840x2160 | 1.5 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-light_3840x2160_1.5.png) |
| Dark | 1920x1080 | 1 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-dark_1920x1080_1.png) |
| Dark | 1920x1080 | 1.5 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-dark_1920x1080_1.5.png) |
| Dark | 3840x2160 | 1 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-dark_3840x2160_1.png) |
| Dark | 3840x2160 | 1.5 | [PNG](inv-multiselect-artifacts/render/prefs-inventory-dark_3840x2160_1.5.png) |

Artifacts, temporary CPU binaries and logs stay in the owned worktree and are not committed. Reproducible fixture sources and the renderer wrapper are committed.

## Limits and handoff

No viewer build, viewer objects, Windows cross-build, live inventory transaction, GPU/viewer/test-box session, push/tag/deploy, tracker write, or other/.claude worktree write was performed. The permitted standalone CPU fixtures and inert software renders validate state/dispatch seams and visuals; full viewer compilation and live avatar/world/IM/destructive integration remain for the parent-owned integration environment. Parent final review reports no outstanding blockers. No HERDR_ENV is available here; the primary relays the exact READY handoff without this worker waiting for that relay.
