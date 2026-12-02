---
id: license
title: Licenses
description: CySokl terms and the separate documentation toolchain notices.
section: Reference
parent: overview
order: 100
revision: 2
---

## CySokl {#cysokl}

CySokl uses the MIT license. Copyright (c) 2026 MrMybal CyberAlien.
Retain the copyright and permission notice when distributing copies or substantial
portions. The software is supplied without warranty. The complete terms are in
[LICENSE](DocData/licenses/CySokl.txt).

The default C++ build uses only the standard library and compiler intrinsics.
Optional profiling uses [CyInsightLib](https://github.com/MrMybal/CyInsightLib),
under [MIT](DocData/licenses/CyInsightLib.txt), as a shared runtime when tracing is enabled.
XXH64 is implemented from its public
specification rather than importing the xxHash implementation.

## Documentation {#documentation}

| Component | License and complete notice | Scope |
| --- | --- | --- |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](DocData/licenses/CyDoc.txt) | This local HTML reader and its generator |
| [marked](https://github.com/markedjs/marked) | [MIT](DocData/licenses/marked.txt) | Markdown compilation at generation time |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](DocData/licenses/PrismJS.txt) | Code highlighting at generation time |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](DocData/licenses/esbuild.txt) | Reader bundling at generation time |

These tools are separate from the CySokl C++ runtime. The reader uses local scripts
and styles, with no enabled media modules. Preserve the complete `DocData/`
directory, including its notices, when copying this manual.
