# TeX Assistant · Third-party notices

Copyright (C) 2026 TeX Assistant contributors

TeX Assistant v1.0.0 licenses its own code under the [GNU Affero General Public License, version 3 only](LICENSE) (**AGPL-3.0-only**). The [project notice](NOTICE) explains how to obtain the corresponding source and states the warranty disclaimer. Third-party software, fonts and other materials retain their own terms, copyright notices and attribution.

## Qt libraries under LGPLv3

The Windows x64 plugin uses [Qt Core](https://doc.qt.io/qt-6/qtcore-index.html), [Qt Gui](https://doc.qt.io/qt-6/qtgui-index.html) and [Qt Widgets](https://doc.qt.io/qt-6/qtwidgets-index.html) under the **GNU Lesser General Public License, version 3**. The Qt Company Ltd. and other Qt contributors hold the copyright in these libraries. Copies of [LGPL v3](licenses/LGPL-3.0.txt) and [GPL v3](licenses/GPL-3.0.txt) accompany both packages.

TeX Assistant dynamically links to the host's `Qt6Core.dll`, `Qt6Gui.dll` and `Qt6Widgets.dll`. TeXstudio supplies these shared libraries separately. Users may replace them with interface-compatible modified versions and reverse engineer the combined work to debug changes to these libraries.

To test a replacement, close the editor, use a separate portable installation and keep the dependencies compatible with the host's architecture and ABI. The regular installer checks versions and architecture. It does not pin Qt DLL hashes. The optional update tool can compare the Qt Core hash with an existing test record. A changed build may require a fresh test record. The [source package and build instructions](docs/BUILD.md) let you build and install the plugin separately.

The build uses Qt 6.11.2 headers and import libraries. For upstream sources, choose tag `v6.11.2` or `v6.12.0` in the [Qt Base repository](https://github.com/qt/qtbase), matching the version of Qt in use. For a host build with patches, obtain the matching sources and build information from its distributor. See [Qt's licensing guide](https://www.qt.io/development/open-source-lgpl-obligations).

## Included with the sidebar

| Component | What the package contains | Attribution and license |
| --- | --- | --- |
| [MathJax 3.2.2](https://github.com/mathjax/MathJax-src/tree/3.2.2) | The offline renderer uses the JavaScript distribution of `mathjax-full`, including SVG glyph paths and metrics. | The MathJax Consortium and contributors. [Apache License 2.0](vendor/mathjax/LICENSE). Keep the notices inside the distribution, including Peter Jipsen and the ASCIIMathML.js contributors' notice in the legacy AsciiMath component. |
| MathJax TeX glyphs | The JavaScript tables contain the drawing data. The browser font files are outside this distribution. | The upstream TeX font metadata credits Design Science, Inc. and The MathJax Consortium. See the [reserved font names and SIL Open Font License 1.1](licenses/MathJax-font-OFL-1.1.txt). |
| [MinGW-w64](https://www.mingw-w64.org/) | The compiled plugin can include startup and support code from the Windows toolchain. | Keep the [MinGW-w64 runtime notices](licenses/MinGW-w64-runtime.txt), [winpthreads notice](licenses/winpthreads.txt) and [LGPL v2.1](licenses/LGPL-2.1.txt) for the components identified in those notices. |
| [GCC 15.1](https://gcc.gnu.org/releases.html) | The compiler and standard library headers can contribute code to the DLL. | See [GPL v3](licenses/GPL-3.0.txt) and the [GCC Runtime Library Exception 3.1](licenses/GCC-exception-3.1.txt). The exception applies only to eligible code and compilations. |

MathJax comes from the [published package](https://registry.npmjs.org/mathjax-full/-/mathjax-full-3.2.2.tgz). The distribution selects `js/`, `package.json` and `LICENSE` without changing their contents. The unused MathML 3 transform directory is omitted. The [manifest](vendor/mathjax-manifest.json) records the archive hash. No additional npm modules are bundled. The renderer loads a fixed set of TeX modules from this directory.

## Software supplied separately

| Dependency | Purpose and terms |
| --- | --- |
| [TeXstudio](https://github.com/texstudio-org/texstudio) | Editor and macro host. See its [GNU GPL v3 license](https://github.com/texstudio-org/texstudio/blob/master/COPYING). |
| [Python](https://docs.python.org/3/license.html) | The installer and bridge run on a local Python installation. Its distribution includes the PSF License and component-specific notices. |
| [Node.js](https://github.com/nodejs/node/blob/main/LICENSE) | Optional runtime for local formula rendering. Its distribution includes the Node.js license and bundled dependency notices. |
| [PyMuPDF](https://github.com/pymupdf/PyMuPDF) and [Pillow](https://github.com/python-pillow/Pillow/blob/main/LICENSE) | The figure generator imports these Python packages on demand. PyMuPDF and MuPDF have [AGPL v3 and commercial options](https://artifex.com/licensing). Pillow uses MIT-CMU terms. Review the actual wheel licenses, native dependencies and font permissions before redistributing any of them. |
| TeX distribution and packages | The editor runs the user's configured compiler. TeX engines, packages, fonts and document assets have their own terms. |
| [OpenAI Codex](https://github.com/openai/codex) | Local App Server integration. The [CLI repository](https://github.com/openai/codex/blob/main/LICENSE) uses Apache 2.0. The desktop application and service are supplied separately under their applicable terms. This package contains no OpenAI executable, account, credentials or service entitlement. |

The Windows build relies on runtime libraries available on the host. Redistributors who add Qt, GCC libraries, a Python environment or any other runtime must review the resulting package again. A license for the plugin does not grant rights to redistribute those external products.

## Acknowledgments

[Zotero Codex](https://github.com/RTLiang/zotero-codex) inspired the paper-reading workflow. We include its [MIT notice](licenses/Zotero-Codex-MIT.txt) for attribution. TeX Assistant has its own TeXstudio integration and build. Users do not need the Zotero extension.

TeX Assistant is an independent community project. TeXstudio, Qt, Zotero, OpenAI and Codex names identify the relevant software or service. They remain the property of their respective owners. See [source and distribution details](docs/PROVENANCE.md).
