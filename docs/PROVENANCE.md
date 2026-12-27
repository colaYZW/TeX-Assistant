# Source and distribution

**TeX Assistant v1.0.0 · Windows x64**

Copyright (C) 2026 TeX Assistant contributors

The project releases its own source code under the [GNU Affero General Public License, version 3 only](../LICENSE) (**AGPL-3.0-only**). This license also applies to its documentation, examples and original artwork to the extent contributors hold rights in them. Contributors retain their respective rights. Third-party materials remain under the terms recorded in the [third-party notices](../THIRD_PARTY_NOTICES.md).

## Obtain the corresponding source

Download the [corresponding source](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-source.zip) and [Windows package](https://github.com/colaYZW/TeX-Assistant/releases/download/v1.0.0/TeX-Assistant-v1.0.0-windows-x64.zip) from the [v1.0.0 release](https://github.com/colaYZW/TeX-Assistant/releases/tag/v1.0.0). Both archives are available on the same terms at no extra charge for the source. For offline sharing, include both archives. Compare each file with `SHA256SUMS.txt` before extracting it.

The source package includes the native plugin and its resources, the Python backend, the editor macro, build and installation scripts, SDK checksums, tests and bundled dependencies. Follow the [build instructions](BUILD.md) to compile and install your own version. The [project notice](../NOTICE) summarizes redistribution rights and the warranty disclaimer.

## Source inventory

| Area | Origin and contents |
| --- | --- |
| Editor integration | The C++ code under `native/` implements a Qt style plugin that attaches a dock to the editor. The editor bridge and macro generator connect it to the active document. |
| Local service integration | The Python modules under `backend/` communicate with [Codex App Server](https://developers.openai.com/codex/app-server/). Desktop handoff also depends on the installed application's local messaging behavior. No desktop application bundle or extracted application code is needed to build the plugin. |
| Installer and build | The installer, host macro and build helpers were adapted for the public edition. The SDK inputs are pinned in `tools/sdk-lock.json` in the source distribution. The project ships no compiler, SDK or editor installation. |
| Assets and examples | Xiao Xiju (小西橘) is the AI-generated icon selected for this project. The original 1254 × 1254 PNG is at `native/toolbar-default.png`. Both READMEs and `native/toolbar.qrc` reference this asset. The sample paper uses fictional observations. |
| Vendor files | The MathJax package and the licenses are third-party materials. See [notices](../THIRD_PARTY_NOTICES.md) for terms and redistribution details. |

## Component provenance

1. **Inspiration.** [Zotero Codex](https://github.com/RTLiang/zotero-codex) inspired the paper-reading workflow. Both archives include the [upstream MIT notice](../licenses/Zotero-Codex-MIT.txt). The TeXstudio integration builds independently.
2. **MathJax.** The npm archive's SHA-256 is `d8f080d2e4bdfb75284aac34d5eff155002eca47798b1d4e4bde31453e653f87`. We compared 1,302 files with the upstream archive, then excluded seven unused MathML 3 files under `js/input/mathml/mml3/`. The upstream stylesheet contained absolute build paths. All 1,295 shipped files match their upstream entries byte for byte. The archive has no separate top-level NOTICE. The [SVG tables](https://github.com/mathjax/MathJax-src/blob/3.2.2/ts/output/svg/fonts/tex/normal.ts) are distributed in the JavaScript code. The font notice reproduces the reserved names from the upstream font metadata and the [SIL OFL 1.1](https://openfontlicense.org/open-font-license-official-text/). The bundle excludes stand-alone WOFF files.
3. **Native build.** The Windows DLL's import table lists `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Widgets.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `KERNEL32.dll` and `msvcrt.dll`. The runtime notices came from the MinGW-w64 toolchain distributed with the pinned Qt SDK. The GNU license texts and GCC runtime exception in `licenses/` came from that toolchain. Dynamic dependencies must be available on the target machine.
4. **Optional packages.** The image-generation path imports PyMuPDF and Pillow locally. It may embed a font from the user's installed MuPDF runtime in a generated PDF. Users should check material and font rights before distributing generated artwork. The runtime packages are excluded from the release.

## Redistribution

- When offering binaries online, provide the matching source alongside them under [AGPLv3 section 6](../LICENSE). If you change the program, identify your modifications and their dates. Retain the license and applicable notices.
- If users interact remotely with your modified version over a computer network, offer them access to its corresponding source as specified in [AGPLv3 section 13](../LICENSE).
- The plugin uses Qt Core, Gui and Widgets under LGPLv3. The host provides replaceable shared libraries. See [Qt source and licensing information](../THIRD_PARTY_NOTICES.md) for details.
- The TeXstudio editor, Qt runtime, Python environment and Codex applications are supplied separately. Their respective licenses continue to apply if you distribute them.
