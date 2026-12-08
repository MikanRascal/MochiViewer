# #1734 final residual admission census and released panel fix

Pinned primary source: `42a933fdd145d424a6c5b5f7b67f64c23d003c1f`. Owner-configured gpt-6.1-sol/high; no Luna/Terra/descendants. Own branch/tree: `net/1734-residual-report`, `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1734-residual-report`.

At this pinned snapshot, the focused manual review found one actual unowned ignored LLAdmission call: `LLInventoryPanel::callbackPurgeSelectedItems`, originally `indra/newview/llinventorypanel.cpp:1957`. Parent explicitly released that callback, its necessary confirmation/header wiring, and focused fixture after file overlap was flagged. It is fixed in **`8a57c147ac25ced7fd77aecfe4ae2d39cb00594e`**. No additional unowned actual discard was confirmed. **133 actual bare typed calls remain in explicitly assigned pending families at the pinned snapshot.** They must not be mistaken for completed work or silently removed from the final integration gate.

## Current classification

The committed `codex_net_1734_residual_classified.tsv` records each of 149 focused locations with file, pinned line, method, disposition and owner/type receipt:

| Disposition | Locations | Receipt |
| --- | ---: | --- |
| Owned pending | 133 | Parent-confirmed families below; no edits by this worker |
| Repaired released gap | 1 | Panel purge callback, source commit 8a57c147ac |
| Different return type/overload | 13 | Local void/bool/LLUUID methods below |
| Typed helper already handles native refusal | 2 | Experience refresh helper's explicit notice/weak model continuation |

| Pending owner | Locations | Pinned files |
| --- | ---: | --- |
| Dewey appearance/wearables | 37 | llagentwearables.cpp, llappearancemgr.cpp |
| Gauss bridge/functions/gallery/attachments | 42 | llinventorybridge.cpp, llinventoryfunctions.cpp, llinventorygallery.cpp, llinventorygallerymenu.cpp, lloutfitgallery.cpp, lloutfitslist.cpp, llpaneleditwearable.cpp, llviewerattachmenu.cpp |
| Carver helper/model/background | 17 | llinventorymodel.cpp, llinventorymodelbackgroundfetch.cpp, llviewerinventory.cpp |
| Huygens favorites/gesture/link/thumbnail | 15 | llfavoritesbar.cpp, llfloatergesture.cpp, llfloaterlinkreplace.cpp, llfloaterchangeitemthumbnail.cpp |
| Fermat landmark/places/accept destination | 10 | llfloatercreatelandmark.cpp, lllandmarkactions.cpp, llnewuiplace.cpp, llpanelplaces.cpp, slacceptdestination.cpp |
| Russell RLV/AO | 11 | rlvinventory.cpp, slaosets.cpp |
| Franklin legacy prefix | 1 | llviewermenufile.cpp:1120 |

Parent specifically confirmed Fermat owns new UI place, panel places and accept destination (parent's GMDX completion did not include accept destination); Gauss owns outfit gallery/outfits list/edit wearable as well as bridge/functions. Carver is not the bridge/functions owner. Gauss `01a21f86-b0a2-7700-8e88-40bbdd933451` was notified before and after the released panel change. Other owned families were not reopened.

Concrete pending bugs remain visible in the classification: slacceptdestination.cpp:268 publishes pending-create state before an ignored refusal can leave it waiting forever; llnewuiplace.cpp:944/954 announces and holds a star before checking create/copy admission; llpanelplaces.cpp:822/967 ignores save/copy admission while committing UI/model state; lloutfitgallery.cpp:1878 clears rename demand after an ignored update. These were flagged, mapped to their actual owners by parent, and left untouched here.

## False matches and wrappers

These are not discarded LLAdmission results at the listed call sites:

- llpanellogin.cpp:861/1400 calls local `void LLPanelLogin::updateServer()` for grid/login UI, not inventory updateServer.
- llfloatermeshbulkupload.cpp:1389/1419/1586/1593 calls its `void ensureFolder()` controller, whose typed create is handled inside; the same basename as another class's typed ensureFolder is not sufficient evidence.
- llfloatereditenvironmentbase.cpp:367/372 and llsettingsvo.cpp:150 call `void LLSettingsVOBase::createInventoryItem` overloads with save-state/created/refused callbacks. They are not LLMaterialEditor's typed createInventoryItem API.
- llmaterialeditor.cpp:1970 calls its `bool updateInventoryItem`, not the SettingsVO LLAdmission overload. This narrow classification does not certify all bool-result UI semantics; Franklin owns the material family.
- llpanelmaininventory.cpp:1996 calls its `void saveTexture(LLSD)` UI action, not material editor's typed texture phase.
- llinventorymodelbackgroundfetch.cpp:713 calls `void bulkFetchViaAis()`; the typed overload takes FetchQueueInfo.
- llviewermenufile.cpp:1159 uses the filename-based `LLUUID upload_new_resource(...)` overload, not the typed resource-pointer overload; Franklin owns legacy behavior.
- llpanelexperiencepicker.cpp:149 and llpanelexperiences.cpp:101 explicitly discard the refresh helper's redundant status. The helper itself assigns the native cache admission, emits a refusal notice, retains only a weak model/member continuation, and separately reports read errors. These are internally handled wrapper results, not silently ignored native cache admission. No new void casts were added.

Common-name raw matches such as vector reserve, thread/timer start, renderer dispatch, constructor/comparator after, metrics/body snapshot and unrelated submit/advance are not automatically typed API calls. Receiver/overload checks show the relevant typed bulk/sound/queue roots return or guard their statuses. Inventory bridge's source `submit(Draft&&)` is bool and its pump assigns/branches on typed dispatch. Background `start(UUID,bool)` is void. Chunked purge's UUID-mode start is a void compatibility wrapper; it checks reservation admission, then assumes allocation-free activation of its fresh valid reservation (its existing activated-variable void cast is not a new discarded caller result). This review does not replace the native purge reservation/activation proof or authorize new casts.

## Derivation, reproduction and limits

`agents/codex_net_1734_residual_census.py` reads immutable pinned Git blobs using ls-tree/cat-file. It cannot accidentally audit primary WIP or relabel this branch's panel fix as the old snapshot. It derives names from **all LLAdmission declarations/definitions in tracked indra .h/.cpp**, including all public llviewerinventory.h/model/functions APIs, rather than maintaining a hand list. In particular `remove_inventory_object` is derived from llviewerinventory.h and exposed the repaired panel gap. 80 distinct unqualified return-method names were derived; that is not an overload/API count.

Command: `timeout 45 python3 -I -u -X cpu_count=1 agents/codex_net_1734_residual_census.py`; the script sets absolute nice19 and makes no source writes. Raw lexical metrics: 406 declaration/definition contexts, 451 assigned/returned/enclosed-expression contexts, 3504 generic get receivers skipped for targeted cache review, and 1004 broad candidates. Filtering the eight common-name families for explicit overload/receiver review leaves the 149-location table above. Cache callback-get direct receivers/aliases and typed pipeline callback signatures were separately searched; no additional unowned bare typed cache call was found.

This is **lexical name/context collection plus manual source/ownership classification, not an AST, overload resolver, C++ parser, call-graph proof or native-build result**. It does not prove that every assigned result is used correctly later, model macros/indirect callbacks fully, or erase pending owner work. Common-name/noise counts are not counts of actual bugs. Primary must rerun the final native/full source gate after joins and reconcile the pinned table against the new combined revision.

## Released panel fix, exact behavior and validation

Source pick: `8a57c147ac25ced7fd77aecfe4ae2d39cb00594e`. Changed only llinventorypanel.cpp/.h plus the canonical check/fixture `scripts/check/checks/inventory_panel_purge_admission.py`, `scripts/check/inventory_panel_purge_admission_fixture.cpp.in`.

The actual symbol is callbackPurgeSelectedItems, reached by purgeSelectedItems (the coordinator described this as deleteSelectedItems). The confirmation retains at most 512 UUIDs, with an explicit TooLarge notice before selection-copy allocation. It captures the weak originating panel, not whichever panel is active later. The callback stops at the first refused remove_inventory_object and reports its real admission status. Every unsubmitted/refused row stays selected. Only admitted rows are deselected; no local deletion, whole-selection clear, stale reselection or automatic replay. Repeated confirmations skip already deselected or missing rows. Weak owner and fresh row lookup after the native call handle synchronous row/owner removal.

Focused command: `python3 -I -u -X cpu_count=1 scripts/check/run.py --only inventory-panel-purge-admission --only win-macros`, absolute nice19, timeout180, serial, owned disk TMPDIR `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-residual-tmp`. **2 PASS, exit0, no warnings**. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-residual-panel-focused.log`; git diff --check PASS. No interrupted/failed fixture attempt for this fix.

The fixture executes both actual production methods with inert UI/model/native removal. It tests Accepted-prefix then Busy, all typed refusal codes, explicit retry without prefix replay, cancellation, late/dead owner, synchronous row removal/owner destruction, changed current selection and the 513-item pre-copy bound. It does not call a live write path or delete real inventory. Native view compilation, server/model completion and final full source gate remain primary/owner responsibilities. No full suite, viewer build/run, GPU/AMD box, production traffic, push/tag or Forgejo write was performed. No new settings, hidden retry queue or blanket void casts.

All files for this audit and report are confined to this own report branch. The report-only commit containing these docs follows the exact source fix; its SHA is relayed separately. #1735 trial/default remains untouched, and no live network improvement is claimed.
