# BriansOfficeSuite v2.42.0 User Manual & Keyboard Shortcuts Reference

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
* **Interactive Focus Switching (`Tab` / Click):** Press **`Tab`** or click either the left or right half of the window. The active pane is highlighted with an emerald border (`#34D399`), routing all keyboard typing directly into that workspace.

### Unified Global Search (`Cmd+Shift+F` / `Ctrl+Shift+F`)
* Searches **`BriansWord`** prose, **`BriansSheets`** cell values & formulas across all workbook tabs, **`BriansSlides`** titles, elements, & speaker notes, and **`BriansMail`** senders, subjects, & message bodies simultaneously.
* Selecting any result switches to that application, activates the target sheet tab or slide, and jumps directly to the matching offset or cell coordinate.

### Auto-Save & Crash-Recovery Snapshot Daemon
* Periodically writes atomic IGDC-compressed `.bos` snapshots (`recovery_word.bos`, `recovery_sheets.bos`, `recovery_slides.bos`, `recovery_mail.bos`) to `~/.briansofficesuite/recovery/`.
* If a session terminates unexpectedly, the next launch displays a **Crash Recovery: Unsaved .bos workspace snapshot detected!** banner with one-click **Restore Snapshot**.

---

## 2. BriansWord (Rich Text, Markdown Tables, TOC, HTML5 & PDF/A Export)

* **PieceTable Undo/Redo & Find/Replace All:** Sub-millisecond insertions, deletions, and batch `replace_all_word_occurrences()` with full undo/redo history.
* **PieceTable Undo/Redo Engine:** Sub-millisecond insertions, deletions, and multi-line edits with full command history.
* **Table of Contents (TOC) Auto-Generator:** Click **Insert TOC** (or run **`BriansWord: Generate Table of Contents`** in `Cmd+K`) to extract `#`, `##`, and `###` headings and insert a GitHub-anchored `## Table of Contents` block via undoable history.
* **Markdown Pipe-Table Insertion:** Click **Insert Table (3x3)** to insert formatted Markdown tables rendered as structured grids on the canvas.
* **Live Document Statistics Bar:** Continuously displays **Word Count**, **Character Count** (with and without spaces), **Line Count**, and **Estimated Reading Time** (`~200 WPM`).
* **Real-Time Spellcheck & Persistent Custom Dictionary:** Flags unknown words with inline crimson underlines (`#EF4444`), suggests Levenshtein edit-distance corrections, and persists custom terms to `~/.briansofficesuite/custom_dict.txt`.
* **Table of Contents Generator:** Automatically generate and insert an indented Markdown Table of Contents (`insert_word_toc()`) from `#`, `##`, and `###` headings.
* **Document Statistics HUD:** Real-time word count, character count, paragraph count, sentence count, and estimated reading time (`word_document_stats()`).
* **Word-Wrap, Page Margins, & Print Preview:** Configure **Narrow** (`0.5"`), **Normal** (`1.0"`), or **Wide** (`1.5"`) page margins, toggle word-wrap, insert `---` page breaks, and preview paginated sheets (`set_word_print_preview()`).
* **Multi-Format Export (PDF/A, HTML5, RTF, Markdown, & Plain Text):** Export styled standalone HTML5 (`export_word_html()`) and Rich Text Format (`export_word_rtf()`), LaTeX Source (`export_word_latex()`), Clean XHTML Book Chapter (`export_word_xhtml()`), AsciiDoc (`export_word_asciidoc()`), reStructuredText (`export_word_rst()`), MediaWiki Markup (`export_word_mediawiki()`), Org-Mode (`export_word_org()`), Textile Markup (`export_word_textile()`), BBCode Forum Markup (`export_word_bbcode()`), Creole Wiki Markup (`export_word_creole()`), Perl POD (`export_word_pod()`), UNIX Man Page Troff Markup (`export_word_manpage()`), Typst Markup (`export_word_typst()`), Single-File HTML5 Reader (`export_word_reader_html()`), Gemini Protocol Gemtext (`export_word_gemtext()`), Jupyter Notebook JSON (`export_word_ipynb()`), Static HTML5 Slide Deck (`export_word_reveal_html()`), Static Docusaurus MDX (`export_word_mdx()`), Static Jekyll Markdown (`export_word_jekyll()`), Static Hugo Markdown (`export_word_hugo()`), and Static Eleventy Markdown (`export_word_eleventy()`) with auto-numbered ordered lists (`1.`, `2.`), blockquotes (`>`), tables, and code blocks. Export styled standalone HTML5 (`export_word_html()`), Rich Text Format (`export_word_rtf()`), Markdown (`export_word_markdown()`), Plain Text (`export_word_plaintext()`), or zero-dependency PDF/A files. Export styled standalone HTML5 documents (`export_word_html()`, including responsive tables and code blocks) or crisp vector PDF/A files without external dependencies.

---

## 3. BriansSheets (SIMD Formulas, Multi-Sheet Lookups, Live Charts, & BriansDB SQL)

### Formula Library (Single-Sheet & Cross-Tab `SheetName!Range`)
* **Financial & Cash-Flow Functions:** `=NPV(rate, range)`, `=IRR(range, [guess])`, `=PMT(rate, nper, pv, [fv], [type])`, `=FV(...)`, `=PV(...)`, `=NPER(...)`, and `=RATE(...)`.
* **Linear Regression & Ranking:** `=CORREL(y_range, x_range)`, `=SLOPE(y_range, x_range)`, `=INTERCEPT(y_range, x_range)`, `=RSQ(y_range, x_range)`, `=RANK(num, range, [order])`, `=LARGE(range, k)`, and `=SMALL(range, k)`.
* **Math, Rounding, Trig, & Log Functions:** `=MOD(number, divisor)`, `=POWER(base, exp)`, `=SQRT(x)`, `=ABS(x)`, `=ROUNDUP(x, digits)`, `=ROUNDDOWN(x, digits)`, `=CEILING(x, sig)`, `=FLOOR(x, sig)`, `=SIN(rad)`, `=COS(rad)`, `=TAN(rad)`, `=PI()`, `=EXP(x)`, `=LN(x)`, `=LOG10(x)`, and `=LOG(x, [base])`, `=DEGREES(rad)`, `=RADIANS(deg)`, `=ASIN(x)`, `=ACOS(x)`, and `=ATAN(x)`, `=FACT(n)`, `=COMBIN(n, k)`, `=PERMUT(n, k)`, `=GCD(n1, n2, ...)`, and `=LCM(n1, n2, ...)`, `=TRUNC(x, [digits])`, `=INT(x)`, `=MROUND(x, mult)`, `=ISODD(x)`, `=ISEVEN(x)`, `=ISBLANK(cell)`, and `=ISNUMBER(val)`, `=ISTEXT(val)`, `=ISNONTEXT(val)`, and `=N(val)`, `=RAND()`, `=RANDBETWEEN(bottom, top)`, and `=QUOTIENT(num, den)`, `=BITAND(n1, n2)`, `=BITOR(n1, n2)`, `=BITXOR(n1, n2)`, `=BITLSHIFT(n, shift)`, and `=BITRSHIFT(n, shift)`.
* **Math, Power, & Remainder Functions:** `=MOD(number, divisor)`, `=POWER(base, exp)`, `=SQRT(x)`, and `=ABS(x)`.
* **Arithmetic & Statistical Ranges:** `=SUM(A1:A10)`, `=AVERAGE(...)`, `=MEDIAN(...)`, `=PERCENTILE(range, k)`, `=STDEV(...)`, `=MIN(...)`, `=MAX(...)`, `=COUNT(...)`, plus `Alt+=` Auto-Sum.
* **Math Functions:** `=ROUND(number, digits)`, `=ABS(number)`, `=FLOOR(number, [significance])`, and `=CEILING(number, [significance])`.
* **Cross-Table Lookups:**
  * `=VLOOKUP(lookup_value, Catalog!A2:C10, col_index, [range_lookup])`
  * `=XLOOKUP(lookup_value, Catalog!A2:A10, Catalog!B2:B10, [if_not_found])`
* **Multi-Criteria Conditional Aggregation:**
  * `=SUMIFS(Telemetry!C2:C10, Telemetry!A2:A10, "Falcon", Telemetry!B2:B10, "Nominal")`
  * `=COUNTIFS(...)`, `=AVERAGEIFS(...)`, `=MAXIFS(...)`, and `=MINIFS(...)` (supporting `=`, `<>`, `>`, `>=`, `<`, `<=`, and `*` wildcards).
* **Logical & Boolean Combinators:**
  * `=IF(AND(A2>100, OR(B2="Nominal", NOT(C2=1))), "Launch", "Hold")`
  * `=IFERROR(expr, fallback)` catching `#N/A`, `#REF!`, `#DIV/0!`, `#VALUE!`, and `NaN`.
* **String & Substring Functions:**
  * `=TEXTJOIN(delimiter, ignore_empty, range1, ...)`, `=CONCAT(...)`, `=LEFT(text, n)`, `=RIGHT(text, n)`, `=MID(text, start, n)`, and `=LEN(text)`.
* **Live BriansDB Queries (`=SQL(...)`):** Query embedded BriansDB tables directly inside cells (`=SQL("SELECT COUNT(*) FROM telemetry")`).

### Live Charts, Pivot Tables, & Viewport Controls
* **Live Chart Data-Range Auto-Sync:** Bind **Bar**, **Line**, or **Pie** charts (`Bind Bar/Line/Pie Chart`) to any label/value range; editing upstream cells automatically refreshes chart geometry in real time.
* **Export Live Chart to BriansSlides:** Click **Export Chart to Slide** (or run via `Cmd+K`) to serialize the active live chart into a native vector chart element on a `BriansSlides` slide.
* **Pivot Tables (`PivotTableEngine`):** Materialize **`SUM`**, **`AVG`**, or **`COUNT`** group-by summary tables into any destination range.
* **Cell Number Styles & Frozen Panes:** Format ranges as **`$ Currency`**, **`% Percent`**, or **`1e+0 Sci`**, freeze header rows/columns, and import/export RFC-4180 CSV/TSV files.

---

## 4. BriansSlides (Slide Master Themes, Deck Reordering, Transitions, & Presenter View)

* **Slide Background Color Picker & Gradient Presets:** Customize individual slides with solid colors (`set_slide_background_color()`) or vertical gradients (`CosmicIndigo`, `SunsetHorizon`, `EmeraldAurora`, `MidnightSteel`).
* **Slide Aspect Ratio, Transition Duration, & Speaker Notes Overlay:** Switch between **`16:9`** and **`4:3`** (`set_slide_aspect_ratio()`), tune slide transition duration (`set_slide_transition_duration_ms()`), and toggle the presenter speaker-notes overlay (`set_slide_speaker_notes_visible()`), and toggle rule-of-thirds / center alignment guides (`set_slide_grid_guides_visible()`, `set_slide_grid_spacing_px()`), align slide headers (`set_slide_title_alignment()`), and toggle the bottom slide progress bar (`set_slide_progress_bar_visible()`), and toggle the accent slide stage frame (`set_slide_frame_visible()`), and toggle the footer date stamp (`set_slide_date_visible()`, `set_slide_date_text()`), and customize slide subtitle color (`set_slide_subtitle_color()`, `clear_slide_subtitle_color()`), and select custom slide bullet markers (`set_slide_bullet_style()`), and adjust header font scale (`set_slide_title_scale()`).
* **Slide Aspect Ratio Switcher (`16:9` vs `4:3`):** Toggle between **`16:9` Widescreen** and **`4:3` Classic** stage geometry (`set_slide_aspect_ratio()`).
* **Slide Grid Overview / Thumbnail Strip Mode:** Toggle multi-slide thumbnail overview (`set_slide_overview_mode()`) to inspect and jump across slides.
* **Slide Layout Templates:** Switch slides between **`Title`**, **`TwoColumn`**, and **`FullChart`** (`apply_slide_layout_template()`) with automatic column dividers and chart framing.
* **Slide Master Themes, Font Scales, Accent Colors, & Footers:** Switch themes (**Dark Nebula**, **Solarized Light**, **Blueprint**), customize title/body font scales and accent colors, and configure deck-wide footer text & slide numbers (`set_slide_footer_text()`, `set_slide_numbers_visible()`), plus custom background watermark badges (`set_slide_watermark()`).
* **Slide Master Themes, Font Scales, & Accent Colors:** Switch themes (**Dark Nebula**, **Solarized Light**, **Blueprint**) and customize title/body font scales and accent colors (`set_slide_master_font_scales()`, `set_slide_master_accent_color()`).
* **Slide Master Themes:** Switch between **Dark Nebula**, **Solarized Light**, and **Blueprint** (cobalt CAD drafting grid) in one click.
* **Slide Duplication & Reordering:** Use **Duplicate Slide**, **Move Up**, and **Move Down** (or `Cmd+K`) to clone and reorder slides while keeping speaker notes, transitions, and exported vector charts synchronized.
* **Standalone HTML5 Slideshow Export:** Export any presentation deck (`export_slides_html()`) styled with your active Slide Master Theme, keyboard arrow navigation, and speaker notes.
* **Vector Transition Effects & Presenter View:** Configure per-slide **`Fade`**, **`SlideLeft`**, or **`Zoom`** transitions, rehearse auto-advance timings, and present with per-slide speaker notes alongside a live `MM:SS` timer.

---

## 5. BriansMail (Folders, Unread Badges, Contact Auto-Complete, & Encrypted Vault)

* **Cc / Bcc Recipient Toggle:** Expand Cc and Bcc recipient fields in the compose view (`set_mail_cc_recipient()`, `set_mail_bcc_recipient()`).
* **In-Message Find & Match Counter:** Search inside the active message body with a live match counter (`set_mail_body_find_query()`, `count_selected_mail_matches()`).
* **Batch Mark-All-As-Read:** Mark every message in the active filtered view as read in one click (`mark_all_filtered_mail_read()`).
* **Subject Prefix Tagging:** Prepend or strip bracketed workflow tags (`[ACTION]`, `[APPROVED]`) on the selected message (`prefix_selected_mail_subject()`, `strip_selected_mail_subject_prefixes()`).
* **Sender Domain Filtering:** Filter the active message list by sender domain (`set_mail_sender_domain_filter()`, `clear_mail_sender_domain_filter()`).
* **Priority Auto-Tagging Rules:** Automatically classify incoming messages by keyword (`add_mail_auto_priority_rule()`, `apply_mail_auto_priority_rules()`).
* **Message Read-Time & Word Count Estimate Badge:** Real-time word count, character count, and estimated reading time (`selected_mail_stats()`) displayed for the active message.
* **Message Export to Markdown & Plain Text:** Export any selected email with headers and body (`export_selected_mail_markdown()`, `export_selected_mail_text()`), or standard RFC-5322 `.eml` files (`export_selected_mail_eml()`).
* **Folders, Message Count Badges, & Unread Counters:** Live folder badges (`Inbox (N)`, `Starred (N)`, `Sent (N)`, `Drafts (N)`, `Archive (N)`), unread toggles, and auto-saved drafts (`save_mail_draft()`, `load_mail_draft()`).
* **Folders & Unread Badge Counters:** Filter messages across **`Inbox`**, **`Starred`**, **`Sent`**, and **`Drafts`**, auto-save and resume drafts (`save_mail_draft()`, `load_mail_draft()`), toggle star/flag status, toggle read/unread per message, or click **Mark All Read** with live unread badge counts per folder.
* **Message Priority Flags & Priority Filter:** Tag messages as **`High`**, **`Normal`**, or **`Low`** priority (`set_mail_priority()`) and filter folders by priority (`set_mail_priority_filter()`), and attach follow-up snooze reminders (`snooze_mail_message()`).
* **Quick-Reply Templates & Thread Grouping:** Insert one-click canned replies (`apply_mail_quick_reply()`) and collapse `Re:`/`Fwd:` threads into conversation view (`set_mail_thread_grouping()`).
* **Reply, Forward, & Signature Auto-Append:** Configure a persistent email signature (`set_mail_signature()`) that automatically appends when replying, forwarding, or composing.
* **Reply & Forward Thread Pre-Fill:** Click **Reply** or **Forward** (`reply_to_selected_mail()`, `forward_selected_mail()`) to pre-populate recipients, `Re:`/`Fwd:` subjects, and quoted thread context.
* **CC / BCC Recipients & Contact Auto-Complete:** Specify **To**, **CC**, and **BCC** recipients (`set_mail_cc_bcc()`) with persistent sent-message metadata.
* **Contact Address Book Auto-Complete:** Automatically indexes contacts from message history and explicit address book entries (`add_mail_contact()`), offering clickable recipient suggestions as you type in the Compose `To:` field.
* **Encrypted `.bos` Storage & Binary Attachment Vault:** Pack arbitrary binary files (`.pdf`, `.bos`, `.csv`, `.png`) into messages using `MailAttachmentVault` (`BOS_MATT`) and extract them cleanly back to disk.

---

## 6. Building & Running from Source

    git clone --recursive https://github.com
    cd BriansOfficeSuite
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j$(sysctl -n hw.ncpu)

    # Launch interactive GPU window
    ./build/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite --gui

    # Run headless verification suite
    ./build/BriansOfficeSuite.app/Contents/MacOS/BriansOfficeSuite --headless
