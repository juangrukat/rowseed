# Rowseed desktop UX and upgrade research

**Current direction.** Rowseed now combines structured collections with an optional Visual Library. The library borrows the idea of collecting once and organizing through tags and smart folders from [Eagle](https://en.eagle.cool/). A saved view points to records in its collection. It owns no attachments. This is useful for an inventory owner who wants both a table ordered by warranty expiry and photo cards filtered to the living room.

**Next product experiment.** Ask five people to collect a picture, document and link, tag two of them, then find both a day later. Record time, duplicate entries and missed results. If tagging is the bottleneck, prioritize multi-selection and batch tags. If people look in the wrong collection, prioritize workspace-wide search. The present implementation uses free-text tags and collection-scoped views. It has no browser capture extension, similarity search or duplicate detection.

This review used local Qt 5 and Qt 6 builds, isolated workspaces, synthetic SQL measurements and product documentation. It did not include interviews or usage analytics. The ranking reflects the impact of a wrong result, the implementation cost and the ability to verify the change locally.

## Changes in this build

- **Finding records.** The regression test reproduced a saved rule changing the toolbar without emitting any update. Plain text and saved rules now drive the same selection, with a clear action for no matches. The active view stays selected. Switching collections clears the query, while refreshing the same collection can reapply it. The table footer uses the model’s actual filter. [Search handling](../widgets/mainwindow.cpp) · [Toolbar](../widgets/viewtoolbarwidget.cpp)
- **Navigation.** Frequent record actions stay visible. Less frequent field operations share a labeled menu with shortcuts. The empty form offers actions appropriate to the missing collection, field or record. This follows the prioritization of common commands in [Apple’s toolbar guidance](https://developer.apple.com/design/human-interface-guidelines/toolbars). Rowseed ships a sample collection, so the welcome panel appears when there is no active collection.
- **Legibility.** The palette test checks field labels against the base surface and selected text against the accent in both themes. The reference is the [W3C 4.5 to 1 contrast criterion](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html). This covers two color pairs. Custom form colors, assistive technology and system scaling still need separate evaluation.
- **Totals.** The footer batches count and up to six aggregates per query. Empty fields can require another batch to find six populated fields. Conditional expressions exclude blanks from the denominator while retaining zero values, using [SQLite aggregate semantics](https://www.sqlite.org/lang_aggfunc.html). The UI now distinguishes a failed summary from zero records. [Implementation](../widgets/tablesummarybar.cpp) · [Regression tests](../tests/GuiSmoke/tst_guismoketest.cpp)

### Measurement

On Apple Silicon, Python’s in-memory SQLite 3.55.0 took a median **70.1 ms** for count plus six separate sums and **26.9 ms** for a combined query. Both returned 55,000 matches and identical sums. These are SQL timings for one synthetic distribution. They exclude Qt rendering, disk access and attachment loading.

To repeat, generate 100,000 rows with integer i from 1 to 100,000. Use item-i for name, room-(i modulo 20) for room and the remainders of i divided by 84, 20, 21, 7, 5 and 9 for the numeric fields. Filter both name and room with LIKE '%room-1%' joined by OR. Compare six SUM queries excluding nulls and trimmed blanks plus COUNT(*) with the combined query in TableSummaryBar. Check equality first, then take the median of nine warm runs per variant.

## Upgrade results and remaining checks

| Upgrade | Implemented | Further verification |
| --- | --- | --- |
| Saved search integrity | Field deletion remaps saved columns in the same SQLite transaction, rejects missing rules and drops obsolete sort keys. Rename is one conditional UPDATE. | A forced table conflict tests rollback. It is impossible to infer which field an already damaged legacy rule originally meant. Back up older workspaces first. |
| Named views | The existing collection metadata stores optional mode, sort order and card size. Query-only searches remain readable. [Airtable](https://support.airtable.com/articles/5189551686-getting-started-with-airtable-views) also supports field visibility, a possible future addition. | Test user-defined layouts across a Windows and Linux restart. |
| Incremental loading | Views now request rows as needed. Select-all and print explicitly fetch the whole result. See [Qt incremental fetching](https://doc.qt.io/qt-6/qsqlquerymodel.html#fetchMore). | The test jumps to row 601 and selects 1,200 filtered records. Measure first paint and p95 latency with 100,000 real rows and verify printed and exported IDs. |
| Literal search | New toolbar text treats percent and underscore literally. Existing saved wildcard patterns, rule operators and API searches retain [SQLite LIKE semantics](https://www.sqlite.org/lang_expr.html#like). | Profile before adding [FTS5 trigrams](https://www.sqlite.org/fts5.html#the_trigram_tokenizer). Short searches need a fallback. |
| Visual Library | Dragging local files or choosing Add files copies them in one batch. A failed import rolls back database rows and attempts to remove only newly staged copies. Cards decode up to four images concurrently and cache previews. | Copies run on the UI thread. Measure large videos, low disk space and interrupted imports before enabling unattended ingestion. A process crash can leave an unreferenced copy. |

## Qt decision

Qt 6 is now the primary build. Qt 5.15 remains available for regression checks. [Standard Qt 5 support ended in May 2025](https://www.qt.io/blog/extended-security-maintenance-for-qt-5.15-begins-may-2025). The migration uses [QAudioSource](https://doc.qt.io/qt-6/qaudiosource.html) for recording, an explicit audio output for playback and Core5Compat for legacy text codecs. No SQLite schema conversion is required. See the [build checks](../doc/deployment/README.md).

## Organizer checks and limits

Explore takes a workspace snapshot and displays records in batches of 500. Large workspaces still pay for reading searchable text up front. A useful next measurement is time to first result and peak memory on 100,000 records and 10,000 attachments. Compare this with a persistent search index only after measuring its update and recovery costs.

File analysis compares SHA-256 digests for exact copies and small image grids for approximate matches. Cropped or rotated versions may be missed and unrelated images can have similar colors. The comparison never deletes files. The on-demand [Apple Vision classifier](https://developer.apple.com/documentation/vision/vnclassifyimagerequest) runs on a thumbnail. A user reviews each suggested tag.

Browser capture uses [native messaging](https://developer.chrome.com/docs/extensions/develop/concepts/native-messaging) to save reviewed bookmarks. Test an unpacked installation in each target browser before publishing. Page archiving and automatic image downloads are outside this implementation.

## Release checks still needed

Use a disposable copy of a realistic workspace. Try keyboard-only creation, filtering and clearing in each view. Change themes while the window is open, inspect custom colors and icons, then check the narrowest supported window with long translated labels. Repeat on Windows and Linux. Verify that large selections and edits survive a backup and restore before shipping changes to persistence.
