---
id: license
title: Licences
description: Conditions CySokl et notices des outils de documentation distincts.
section: Référence
parent: overview
order: 100
sourceRevision: 2
---

## CySokl {#cysokl}

CySokl utilise la licence MIT. Copyright (c) 2026 MrMybal CyberAlien.
Conserver le copyright et la notice d'autorisation dans les copies ou parties
substantielles distribuées. Le logiciel est fourni sans garantie. Le texte complet
figure dans [LICENSE](DocData/licenses/CySokl.txt).

La compilation C++ par défaut utilise seulement la bibliothèque standard et les
intrinsèques du compilateur. Le profilage optionnel utilise
[CyInsightLib](https://github.com/MrMybal/CyInsightLib), sous
[MIT](DocData/licenses/CyInsightLib.txt), comme runtime partagé si le traçage est actif.
XXH64 est
implémenté depuis sa spécification publique, sans importer l'implémentation xxHash.

## Documentation {#documentation}

| Composant | Licence et notice complète | Périmètre |
| --- | --- | --- |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](DocData/licenses/CyDoc.txt) | Ce lecteur HTML local et son générateur |
| [marked](https://github.com/markedjs/marked) | [MIT](DocData/licenses/marked.txt) | Compilation Markdown à la génération |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](DocData/licenses/PrismJS.txt) | Coloration du code à la génération |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](DocData/licenses/esbuild.txt) | Assemblage du lecteur à la génération |

Ces outils sont distincts du runtime C++ CySokl. Le lecteur utilise des scripts et
styles locaux, sans module média activé. Conserver le répertoire `DocData/` complet,
notices comprises, lors de la copie de ce manuel.
