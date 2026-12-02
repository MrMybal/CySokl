---
id: diagnostics
title: Erreurs, assertions et callbacks
description: Renvoyer les erreurs récupérables et signaler les violations de contrat.
section: Référence
parent: overview
order: 70
sourceRevision: 1
---

## Renvoyer les erreurs comme valeurs {#result}

```cpp
cysokl::Result<cysokl::Uuid> assetId(std::string_view path) {
    if (path.empty()) {
        return cysokl::Status(cysokl::ErrorCode::InvalidArgument, "empty path");
    }
    return cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, path);
}
```

`Status` conserve un `ErrorCode` et un message facultatif de durée de stockage
statique. Il ne possède pas le texte : employer un littéral, jamais le `c_str()`
d'une chaîne temporaire. `Result<T>` contient une valeur ou un statut d'échec ; il
accepte les types uniquement déplaçables et `Result<void>`. Vérifier `ok()` avant
l'accès. `value()` sur un échec déclenche `CY_PANIC` dans toutes les configurations ;
`operator*` et `operator->` vérifient uniquement en debug.

`CY_TRY(expr)` propage un échec ; `CY_TRY_ASSIGN(declaration_or_lvalue, expr)`
extrait la valeur ou renvoie son statut. Les utiliser dans une fonction dont le
type de retour accepte `Status`. Les codes spécifiques aux modules commencent à
`ErrorCode::UserBase`.

## Choisir un diagnostic {#assertions}

| Macro | Évaluation et échec |
| --- | --- |
| `CY_ASSERT` / `CY_ASSERT_MSG` | Expression évaluée uniquement si les assertions sont actives |
| `CY_VERIFY` / `CY_VERIFY_MSG` | Toujours évaluée ; traitement d'assertion si actif ; renvoie un booléen |
| `CY_ENSURE` / `CY_ENSURE_MSG` | Toujours évaluée ; signalement unique par site si actif ; continue |
| `CY_PANIC` | Toujours fatal, même si le handler renvoie Continue |

Les assertions suivent `CYSOKL_DEBUG` par défaut ; les rapports ensure sont
désactivés par défaut en Shipping. Les messages utilisent le format printf.
Placer les effets de bord indispensables dans du code ordinaire ou une macro
qui évalue toujours son expression.

`setAssertHandler(handler, user)` installe une paire handler/utilisateur sûre entre
threads. Le handler reçoit `AssertInfo` sur le thread en échec et peut être appelé
en parallèle. Il renvoie `AssertAction::Continue`, `Break` ou `Abort` selon le cas ;
un panic termine toujours le processus après le callback. Produire le rapport de
crash dans le callback. Éviter d'y déclencher une autre assertion et retirer les
handlers appartenant à une DLL avant son déchargement.

## Callbacks sans allocation {#callbacks}

`FunctionRef<Signature>` est une vue sans propriété adaptée aux paramètres de
callbacks synchrones. Son appelable doit survivre à chaque invocation. Ne pas
conserver une référence à une lambda temporaire pour un appel ultérieur.

`SmallFunction<Signature, InlineBytes>` possède un appelable uniquement déplaçable,
stocké dans l'objet, sans allocation. Une capture trop grande échoue à la compilation.
Augmenter la capacité ou réduire la capture. Les deux types doivent être non vides avant l'appel.
