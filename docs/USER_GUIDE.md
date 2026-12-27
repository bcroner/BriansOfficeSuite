# BriansOfficeSuite v2.x User Manual & Keyboard Shortcuts Reference

**BriansOfficeSuite** is a local-first, zero-telemetry C++20 productivity suite with native **IGDC (I'm Going To Disneyland Compression)** `.bos` binary storage, **BriansDB** SQL integration, and hardware-accelerated GPU rendering across macOS, Windows, and Linux.

---

## 1. Global Navigation & Workspace Controls

### Universal Keyboard Shortcuts

| Shortcut (macOS / Windows & Linux) | Action | Scope |
| :--- | :--- | :--- |
| `Cmd+K` / `Ctrl+K` | **Open / Close Command Palette** (fuzzy-search & run any suite action) | Global |
| `Cmd+Shift+F` / `Ctrl+Shift+F` | **Unified Global Search** across Word, Sheets, Slides, & Mail | Global |
| `Cmd+F` / `Ctrl+F` | **Find & Replace** inside the active workspace | Word / Sheets |
| `Cmd+Z` / `Ctrl+Z` | **Undo** last edit (`PieceTable` / Cell / Slide history) | Active App |
| `Cmd+Shift+Z` / `Ctrl+Y` | **Redo** undone edit | Active App |
| `Cmd+C` / `Ctrl+C` | **Copy** selection or cell range to system clipboard | Active App |
| `Cmd+V` / `Ctrl+V` | **Paste** clipboard text or TSV range | Active App |
| `Tab` | **Switch Active Focus** between Left and Right panes in Split-Pane Mode | Split-Pane |
| `PageDown` / `PageUp` | **Scroll Sheet Viewport** down/up by 10 rows (preserving frozen headers) | BriansSheets |
| `Alt+=` | **Auto-Sum (`=SUM(...)`)** selected numeric range | BriansSheets |
| `Esc` | Close active overlay or exit GUI window | Global |

### Split-Pane Dual-App Workspace Mode
* **Side-by-Side Editing:** Open the Command Palette (`Cmd+K` / `Ctrl+K`) and select **`Split-Pane: Word + Sheets Side-by-Side`** or **`Split-Pane: Sheets + Slides Side-by-Side`**.
* **Focus Switching:** Press **`Tab`** or click either the left or right half of the window. The active pane is highlighted with an emerald border (`#34D399`), routing all keyboard typing directly into that workspace.

### Unified Global Search (`Cmd+Shift+F` / `Ctrl+Shift+F`)
* Searches **`BriansWord`** prose, **`BriansSheets`** cell values & formulas across all workbook tabs, **`BriansSlides`** titles, elements, & speaker notes, and **`BriansMail`** senders, subjects, & message bodies simultaneously.
* Selecting any result switches to that application, activates the target sheet tab or slide, and jumps directly to the matching offset or cell coordinate.

### Auto-Save & Crash-Recovery Snapshot Daemon
* Periodically writes atomic IGDC-compressed `.bos` snapshots (`recovery_word.bos`, `recovery_sheets.bos`, `recovery_slides.bos`, `recovery_mail.bos`) to `~/.briansofficesuite/recovery/`.
* If a session terminates unexpectedly, the next launch displays a **Crash Recovery: Unsaved .bos workspace snapshot detected!** banner with one-click **Restore Snapshot**.

---

## 2. BriansWord (Rich Text, Markdown Tables, LaTeX, & Spellcheck)

* **PieceTable Undo/Redo Engine:** Sub-millisecond insertions, deletions, and multi-line edits with full command history.
* **Markdown Pipe-Table Insertion:** Click **Insert Table (3x3)** (or run via Command Palette) to insert formatted Markdown tables rendered as structured grids on the canvas.
* **Live Document Statistics Bar:** Continuously displays **Word Count**, **Character Count** (with and without spaces), **Line Count**, and **Estimated Reading Time** (`~200 WPM`).
* **Real-Time Spellcheck & Persistent Custom Dictionary:**
  * Flags unknown words with inline crimson underlines (`#EF4444`) and suggests Levenshtein edit-distance corrections (`<= 2` edits).
  * Click **Add to Dictionary** to save domain terms to `~/.briansofficesuite/custom_dict.txt`, automatically loaded on every startup.
* **Zero-Dependency PDF/A Export:** Exports crisp vector PDF documents directly from `BriansWord` without external libraries.

---

## 3. BriansSheets (SIMD Formulas, Lookups, Pivot Tables, & BriansDB SQL)

### Formula Engine & Cross-Table Lookups
* **Arithmetic & Ranges:** `=SUM(A1:A10)`, `=AVERAGE(B1:B10)`, `=MIN(...)`, `=MAX(...)`, `=COUNT(...)`, plus `Alt+=` Auto-Sum.
* **Cross-Sheet References:** Reference cells across tabs using `=Sheet2!B4 * 1.15` with automatic dependency cascade recalculation.
* **`=VLOOKUP(lookup_value, table_range, col_index, [range_lookup])`:** Searches the leftmost column of `table_range` (exact match when `FALSE`/`0`, sorted approximate match when `TRUE`/`1`) and returns the `col_index`-th column.
* **`=XLOOKUP(lookup_value, lookup_array, return_array, [if_not_found])`:** Searches any vertical or horizontal `lookup_array`, returns the corresponding entry from `return_array`, and supports a custom `[if_not_found]` fallback string or number.
* **Live BriansDB Queries (`=SQL(...)`):** Query embedded BriansDB tables directly inside spreadsheet cells (`=SQL("SELECT COUNT(*) FROM telemetry")`).

### Data Analysis, Formatting, & Viewport Controls
* **Pivot Tables (`PivotTableEngine`):** Group any range by a category column and materialize **`SUM`**, **`AVG`**, or **`COUNT`** summary tables into a destination range.
* **Cell Number Styles:** Format selected cell ranges as **`$ Currency`** (`$1,250.50`), **`% Percent`** (`85.40%`), or **`1e+0 Sci`** (`1.48e+04`), and adjust precision with **`.0+`** / **`.0-`**.
* **Frozen Panes & Multi-Tab Workbooks:** Freeze header rows/columns (`Freeze Panes`), scroll smoothly with **`PageUp` / `PageDown`** or mouse wheel, and import/export RFC-4180 CSV/TSV files.

---

## 4. BriansSlides (Slide Master Themes, Transitions, & Presenter View)

* **Slide Master Themes:** Switch the entire deck's visual palette in one click:
  * **Dark Nebula:** Deep space indigo (`#0F172A`) with violet header and sky-blue accents.
  * **Solarized Light:** Warm cream parchment (`#FDF6E3`) with high-contrast charcoal typography.
  * **Blueprint:** Engineering CAD cobalt (`#0A2540`) with precision drafting gridlines.
* **Vector Transition Effects:** Configure per-slide **`Fade`**, **`SlideLeft`**, or **`Zoom`** transitions with smoothstep interpolation.
* **Speaker Notes & Presenter View:** Open **Presenter View** for per-slide speaker notes alongside a live **`MM:SS` Presenter Timer** (**Start / Pause / Reset**), or run **Rehearse Auto-Advance** to time each slide automatically.
* **Native Mermaid Diagrams:** Embed Mermaid flowcharts and architecture diagrams directly inside slides.

---

## 5. BriansMail (Encrypted Storage & Binary Attachment Vault)

* **IGDC Encrypted Mail & Attachment Vault:** Pack arbitrary binary files (`.pdf`, `.bos`, `.csv`, `.png`) into messages using `MailAttachmentVault` (`BOS_MATT` binary container) and persist them inside `.bos` archives.
* **One-Click Attachment Extraction:** Inspect attachment filenames, MIME types, and byte sizes, and extract attachments back to disk with byte-for-byte integrity.
* **Unified Search & Triage:** Filter messages instantaneously by sender, subject, or body text locally with zero network telemetry.

---

## 6. Building & Running from Source

```bash
git clone --recursive https://github.com
cd BriansOfficeSuite
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j\$(sysctl -n hw.ncpu)

# Launch interactive GPU window
./build/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite --gui

# Run headless verification suite
./build/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite --headless
```
