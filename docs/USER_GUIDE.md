# User guide

On a Mac, use Cmd where this guide says Ctrl.

## Everywhere

| Keys | Action |
| --- | --- |
| Ctrl+1 to Ctrl+4 | Word, Sheets, Slides, Mail |
| Ctrl+O, Ctrl+S, Ctrl+Shift+S | Open, save, save as |
| Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y | Undo, redo |
| Ctrl+F, Ctrl+H | Find, find and replace |
| Ctrl+Shift+F | Search documents, cells, slides and mail at once |
| Ctrl+K | Command palette: every command by name |
| Tab | Switch panes when two apps are side by side (View menu) |
| Ctrl+Q | Quit. Asks first if something changed since the last save |

Each app saves its own `.bos` file. You can also open a file by dropping it on the window or by naming it on the command line: `BriansOfficeSuite report.docx`.

Exports go to your Documents folder, or to your home folder if there is none. The line at the bottom shows the full path. An export replaces an earlier one with the same name.

**After a crash.** Every 15 seconds the documents are copied to `.briansofficesuite/recovery` in your home folder. After a session that did not end normally, the next start offers to restore them. These copies hold the mail too; they are encrypted only if you set a mail file password.

## Word

Write on the left; the formatted page is on the right.

| Type | For |
| --- | --- |
| `# `, `## ` ... | Headings |
| `**bold**`, `*italic*`, `` `code` `` | Character styles |
| `- ` or `1. ` | Lists; two more spaces indent a level |
| `> ` | Quotation |
| ` ``` ` | Code block, start and end |
| `\| a \| b \|` | Table; the Table button inserts one |
| `---` | Page break |

**Pages** shows the text page by page with narrow, normal or wide margins. **Spelling** steps through unknown words with suggestions; your own words are kept in `.briansofficesuite/custom_dict.txt`. The dictionary is English.

## Sheets

Type to fill the selected cell. Enter moves down, Tab moves right, F2 edits, Delete clears. Shift with the arrows or a mouse drag selects a range.

| Keys | Action |
| --- | --- |
| Ctrl+C, Ctrl+X, Ctrl+V | Copy, cut, paste; also to and from Excel. Formulas copied inside the app adjust their references |
| Ctrl+D, Ctrl+R | Fill the selection down, right |
| Alt+= | Sum |
| Ctrl+A | Select everything used |

`12%`, `$1,234.50` and `TRUE` are understood. A leading `'` keeps anything as text. `007` stays text.

Formulas work as in Excel: `=IF(AND(A2>100, B2="Nominal"), "Launch", "Hold")`, other tabs as `='My Data'!A1:C9`, whole columns as `A:A`, fixed references as `$A$1`. Results of several cells spill into the cells beside them. Dates are text in the form `2026-12-31` and can be calculated with.

- **Maths:** SUM PRODUCT SUMSQ SUMPRODUCT ABS SIGN SQRT POWER EXP LN LOG LOG10 MOD QUOTIENT INT TRUNC ROUND ROUNDUP ROUNDDOWN MROUND CEILING FLOOR EVEN ODD FACT COMBIN PERMUT GCD LCM PI SIN COS TAN ASIN ACOS ATAN ATAN2 SINH COSH TANH DEGREES RADIANS RAND RANDBETWEEN BITAND BITOR BITXOR BITLSHIFT BITRSHIFT BASE DECIMAL ROMAN ARABIC
- **Statistics:** AVERAGE MEDIAN MODE MIN MAX COUNT COUNTA COUNTBLANK STDEV STDEV.P VAR VAR.P PERCENTILE QUARTILE LARGE SMALL RANK CORREL SLOPE INTERCEPT RSQ LINEST
- **With conditions:** SUMIF SUMIFS COUNTIF COUNTIFS AVERAGEIF AVERAGEIFS MAXIFS MINIFS, with `">=60"`, `"<>x"`, `*` and `?`
- **Lookup:** VLOOKUP HLOOKUP XLOOKUP INDEX MATCH CHOOSE ROW ROWS COLUMN COLUMNS
- **Logic:** IF IFS SWITCH AND OR XOR NOT IFERROR IFNA ISBLANK ISNUMBER ISTEXT ISNONTEXT ISLOGICAL ISERROR ISERR ISNA ISEVEN ISODD NA
- **Text:** LEFT RIGHT MID LEN TRIM UPPER LOWER PROPER FIND SEARCH SUBSTITUTE REPLACE REPT EXACT CONCAT TEXTJOIN TEXT VALUE CHAR CODE
- **Dates:** TODAY NOW DATE DATEVALUE YEAR MONTH DAY WEEKDAY HOUR MINUTE SECOND DAYS DATEDIF EDATE EOMONTH
- **Money:** PMT PV FV NPER RATE NPV IRR
- **Databases:** SQL

`=SQL("SELECT name, thrust FROM telemetry WHERE thrust > 50 ORDER BY thrust DESC LIMIT 10", "file.bdb")` reads a `.bdb` file. One table per query; AND and OR in WHERE; COUNT, SUM, AVG, MIN and MAX. The BriansDB button finds files and builds the query for you.

Errors: `#CYCLE!` a formula depends on itself, `#SPILL!` something is in the way of a result with several cells, `####` the column is too narrow for the number.

**Sorting** treats the first row as a header. **Pivot** groups by the first selected column and combines the last one. **Highlight** colours the selected cells by value. Charts follow their cells and can be put on a slide. Highlights, filters and charts are not saved with the file; number formats and frozen rows and columns are.

## Slides

Click something to select it, drag it to move it, drag its corner to resize it, and edit its text on the right. **+ Diagram** adds a Mermaid flowchart:

```
graph LR
A[Start] --> B{Check}
B -->|yes| C((Done))
B -->|no| A
```

F5 presents. Arrows, Space or a click move on; Esc returns. **Notes view** adds a timer and your notes at the bottom of the same screen. **Rehearse** advances the slides every five seconds.

## Mail

Open **Account** and enter your address, password and servers. Port 993 (IMAP) and 465 (SMTP) use TLS from the start; tick STARTTLS for 143 and 587. The server's certificate is always checked. Gmail, Outlook and others may require an app password.

- The password stays in memory and is asked for again next time.
- **Fetch** gets recent messages from the inbox. The messages stay on the server and are not marked as read there. Archive, stars, priorities and reminders exist only here.
- **Send** delivers the message. **File under Sent** only keeps it here.
- Closing the form keeps an unfinished message as a draft.
- Bcc addresses receive the message but never appear in it.
- Reminders are notes shown on the message; nothing pops up.

Mail is kept only when you save it (Ctrl+S). Set a **mail file password** in the account window to encrypt the file; it cannot be recovered if you forget it.

## bos-cli

```
bos-cli report.docx data.csv inbox.mbox          # to .bos
bos-cli --out converted --recursive folder/
bos-cli --export report.bos report.pdf           # from .bos
bos-cli --export --password secret mail.bos mail.mbox
```

A password on the command line can be seen by other users of the computer and may stay in your shell's history.
