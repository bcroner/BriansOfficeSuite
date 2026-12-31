# BriansOfficeSuite

A local-first office suite in C++20: word processor, spreadsheet, slides and mail in one window. No telemetry, no account, no cloud. The only network traffic is to the mail servers you enter yourself.

| App | What it does |
| --- | --- |
| **BriansWord** | Markdown-based writing with a live formatted page, spelling check, table of contents and page view. Opens `.docx`, `.md` and `.txt`. Exports Word, PDF, HTML, RTF, LaTeX and about twenty other markup formats. |
| **BriansSheets** | Workbooks with tabs, about 140 functions, spilling array results, charts, pivot tables, filters and conditional colours. `=SQL("SELECT ...")` queries BriansDB `.bdb` files. Opens and exports `.xlsx`, `.csv` and `.tsv`. |
| **BriansSlides** | Text, charts and Mermaid flowcharts on slides, with themes, transitions, speaker notes and a presenter view. Exports PDF and an HTML slideshow. |
| **BriansMail** | IMAP and SMTP over verified TLS, drafts, folders, threads, attachments, contacts, and mail files encrypted with a password. |

`bos-cli` converts documents without a window.

## Build

You need CMake 3.22, a C++20 compiler, SDL2, OpenSSL and zlib.

```bash
# macOS
brew install cmake sdl2 openssl@3
# Debian / Ubuntu
sudo apt install cmake g++ libsdl2-dev libssl-dev zlib1g-dev

git clone https://github.com/bcroner/BriansOfficeSuite.git
cd BriansOfficeSuite
cmake -B build
cmake --build build --parallel
ctest --test-dir build
```

On Windows, install `openssl zlib sdl2` with vcpkg and pass vcpkg's toolchain file to CMake, as `.github/workflows/ci.yml` does.

Start it with `./build/BriansOfficeSuite`, or `open build/BriansOfficeSuite.app` on a Mac.

What happens when something is missing: without SDL2 the app has no window (`bos-cli` still works), without OpenSSL there is no mail over the network and no encrypted mail files, and without zlib most Word and Excel files cannot be opened. CMake warns about each.

### IGDC compression

IGDC, the compression engine of [BriansDB](https://github.com/bcroner/BriansDB), is compiled in when BriansDB is checked out next to this repository (or at `-DBRIANSDB_DIR=...`). Documents are then saved with IGDC. Without it, a simple built-in codec is used. **A build without BriansDB cannot open files saved with IGDC**; it says so.

## Not included

- Calendar
- 3D slides
- Typeset LaTeX equations: `$...$` stays as text (LaTeX export passes it through)
- Pictures in documents and slides

## Documentation

- [User guide](docs/USER_GUIDE.md)
- [File format](docs/FORMAT_SPEC.md)

## License

GNU General Public License, version 3 or later. See [LICENSE](LICENSE). Third-party parts: Dear ImGui (MIT, `third_party/imgui`) and the SCOWL word list (`third_party/scowl/copyright`).
