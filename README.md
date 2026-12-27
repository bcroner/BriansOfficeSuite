# BriansOfficeSuite

**BriansOfficeSuite** is a high-performance, local-first, zero-telemetry productivity suite built in modern **C++20**. Designed as a clean, bare-metal alternative to bloated proprietary office suites, it features native integration with **BriansDB** and **IGDC (I'm Going To Disneyland Compression)** for instantaneous file I/O and ultra-compact document storage.

## Suite Components
* **BriansWord:** Rich-text processor with native LaTeX math rendering, Markdown-hybrid editing, and zero-dependency PDF/A export.
* **BriansSheets:** SIMD-accelerated calculation engine with live `=SQL(...)` cell queries backed by `BriansDB`.
* **BriansSlides:** Hardware-accelerated 2D/3D presentation engine with native Mermaid diagram rendering and 60+ FPS vector transitions.
* **BriansMail:** Local-first encrypted email, calendar, and contact manager with unified indexing.

## Building from Source

```bash
git clone --recursive https://github.com
cd BriansOfficeSuite
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j\$(sysctl -n hw.ncpu)
```

## License
Distributed under the **GNU General Public License v3.0 (GPLv3)**.

## Documentation

- [Full Suite User Manual & Keyboard Shortcuts Reference](docs/USER_GUIDE.md)
