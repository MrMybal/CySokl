# CySokl documentation sources

This workspace generates the public English/French manual. It uses **CyDoc 0.2.0**,
separately from CySokl's C++ build. Reading the exported manual requires neither Node.js
nor a server. The library's default build has no third-party dependency;
optional CyInsightLib instrumentation is configured separately by CMake.

With Node.js 22+ and npm installed, run from this directory:

```sh
npm ci
npm run build
npm run check
```

Both CyDoc commands validate and write `../Documentation/`. Edit `manual/en/` first,
increment its `revision`, translate `manual/fr/`, then update `sourceRevision`. Keep
page IDs and explicit anchors identical across languages. Keep internal working notes,
test results and documentation maintenance instructions outside these content roots.

Distribute the complete `Documentation/` directory. CMake installs it under
`share/doc/CySokl/Documentation/`. Never edit its generated data or reader bundles by hand.

## Pinned generator

`vendor/cydoc-0.2.0.tgz` was built from the official
[CyDoc v0.2.0 tag](https://github.com/MrMybal/CyDoc/tree/v0.2.0), commit
`dd4e7dd2e0372871ae4540d6fb4d4508b0be5924`, using its lockfile, `npm ci`,
`npm run build` and `npm pack --ignore-scripts`. The archive is retained here because
this CyDoc version is not distributed through the npm registry. The local package and
the dependency lockfile pin the generator; do not substitute a registry package named
`cydoc` or upgrade to another release implicitly.

CyDoc and its complete packaged notices retain their original licenses. The public
reader's notices live in `Documentation/DocData/`; they are copied from the installed
packages after generation. No media module is enabled for this text/API manual.
