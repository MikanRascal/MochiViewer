# Proposed interaction and data contract

These are design requirements for a later implementation, not active behaviours in the inert samples. None of the four organisations is selected.

## Every chart

- Use a shared monotonic time range (default 60 s for this study), with 10 s, 60 s and 5 min choices if sufficient retained data exists. A control must show the actual retained duration during warm-up. Timed raw capture retains its existing 3–60 s limit and one-second warm-up; longer live histories are a separate bounded-ring proposal, not a new capture promise.
- Hover or keyboard focus freezes a crosshair and displays time, frame/sample ID, value, unit, source age and validity. The screenshot shows a fixed hover specimen; it is not an event handler. Left/right steps through actual samples, Shift+left/right steps ten, Enter expands, Escape returns to the previous view. Focus and labels convey meaning without depending on colour.
- Click a sparkline to expand its own chart, retain the selected time interval and expose the definition. Drag to brush; offer a keyboard range editor as an equivalent. Pause freezes the displayed range while capture sampling continues; label that distinction. A capture-selection change updates every related pane by frame ID, not by GPU result arrival order.
- Frame time has a zero baseline and a target-frame-budget line. The sample shows 0–60 ms to retain spikes; expanding can use a larger range rather than clipping an outlier. Distribution readouts include window and sample count. Keep p50/p95/p99 frame time distinct from queue-age percentiles and from one-percent-low FPS.
- Memory uses GiB, a zero baseline and a dashed changing device-budget line. Device usage, viewer RSS and system available memory are separately named quantities. Network uses kb/s or explicitly selected kB/s, never silently switching eightfold. Queues use jobs and source stage names, not a dimensionless pressure score. Avoid dual axes that imply a common scale.
- Palette is stable: wall frame white, GPU cyan, main-thread CPU amber, device memory violet, viewer RSS green, UDP inbound blue, outbound pale blue, texture queue tan, mesh queue pale tan. Red marks an invalid/stale/threshold event, not a particular subsystem. The same plotted signal retains its colour in all eight designs.
- Missing GPU queries break the trace; hover explains absent/pending/dropped/partial/complete. Confirmed non-execution in a complete frame can be zero. No unready sample becomes an invented zero. Stale fallback GPU EMA is labelled with age and becomes unavailable after its source threshold.
- A future downsampler must preserve min/max envelopes per pixel bucket so isolated spikes remain visible. Calculate quantiles from original valid samples, not the downsampled image or averaged buckets. Bound total series and render only visible/selected pass rows. Proposed 1 Hz memory/network/queue rings follow source cadence; do not poll worker maps on every draw. None of this sampling is implemented here.

## Trees and capture

The GPU feature tree is searchable by friendly name, description and raw ID. Collapse preserves selection; an ancestor of a search hit remains visible. A selected row shows its complete description and source identity even without hover. Show inactive is a filter, separate from missing-data status. Raw IDs are a diagnostic disclosure, not ordinary user navigation.

A group marked Σ work sums the same-frame, same-population selected leaf work. It does not claim elapsed frame contribution. Envelope rows show inclusive spans and do not add themselves to descendants. Queue branches and roles are explicit. Share is a reference ratio to the matching graphics span and may exceed 100%; never render it as an additive pie. The source CSV's accumulated durations cannot establish a pass-start waterfall or exclusive time. The CPU tree similarly preserves inclusive values; self time remains unavailable when dynamic nesting is not verified.

Keep capture, copy, export, cancellation, warm-up and validity separate states. Raw mode uses original recording IDs and existing bounded export. Copy/export should reuse the established scrubbed capture summary and numeric CSV boundary, not copy arbitrary logs or per-person names. The design shows no live avatar identities.

## Settings ownership and navigation

Performance remains an entry point to existing graphics presets, target FPS, Tune once/Undo, Keep my FPS, complexity, nearby avatars, attachments and HUDs. The existing Preferences editor owns the actual setting transaction. The study's quick-setting rows and buttons are inert. Opening Graphics should focus the relevant existing control; it must not create a second settings model.

Tune once changes configured values and has its existing undo. Keep my FPS applies temporary effective caps; the UI separately names configured and effective quality and current pressure reasons. An illustrative candidate is not a guaranteed gain. Before/after improvement stays unavailable until actual paired measurements exist. Avatar GPU contribution is explicitly estimated; attachment complexity is its own unit, not milliseconds.

Statistics preserves Basic, Render, Texture, Material, Network and Simulator detail under All metrics. The dashboard is a summary, the explorer a catalogue, the tree an attribution view and the streaming layout a stage-focused investigation. Each can open another detail view at the same interval without becoming the other option's primary navigation model.
