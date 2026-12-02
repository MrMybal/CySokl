---
id: memory
title: Allocation et propriété
description: Choisir les allocateurs, installer les hooks et maîtriser les durées de vie.
section: Référence
parent: containers
order: 40
sourceRevision: 1
---

## Politiques des conteneurs {#policies}

Les conteneurs propriétaires de mémoire sur le tas acceptent une politique
d'allocation en dernier paramètre de template. `GlobalAllocator` est vide et utilise
le tas global redirigeable. `AllocatorRef` conserve un pointeur vers un
`cysokl::Allocator` défini par l'application.

```cpp
class FrameArena final : public cysokl::Allocator {
public:
    void* allocate(cysokl::usize size, cysokl::usize alignment) noexcept override;
    void deallocate(void* p, cysokl::usize size,
                    cysokl::usize alignment) noexcept override;
    const char* name() const noexcept override { return "Frame"; }
};
```

Implémenter ces méthodes dans l'application, puis construire
`cysokl::Vector<int, cysokl::AllocatorRef> values(arena)` à partir d'une instance
nommée `arena`. La libération reçoit la taille et l'alignement d'origine ;
`reallocate` est redéfinissable pour une croissance sur place. `defaultAllocator()`
encapsule le tas global.

La construction par copie copie la politique ; l'affectation par copie conserve
celle de destination. Déplacements et échanges transfèrent ensemble politique et
tampon. L'allocateur doit survivre à chaque conteneur possédant l'un de ses tampons,
y compris après déplacement.

## Hooks d'allocation globaux {#hooks}

Installer `AllocatorHooks` avec `setAllocatorHooks()` avant la première allocation
CySokl. Les callbacks reçoivent taille, alignement et pointeur utilisateur pour
l'allocation, puis pointeur mémoire et utilisateur pour la libération. L'allocateur
gère les métadonnées nécessaires à cette libération. Après la première allocation,
les hooks sont figés et toute modification est refusée.

Un `Name` créé dans une initialisation statique peut allouer avant `main`. Éviter
ce schéma lorsque les hooks sont installés dans `main`. Utiliser un `AllocatorRef`
par conteneur lorsqu'une arène doit servir un conteneur sans remplacer le tas global.

## Stockage brut aligné {#aligned}

`alignedAlloc(bytes, alignment)` renvoie `nullptr` en cas d'échec ou de taille nulle
et se libère avec `alignedFree`. `alignedNew<T>`/`alignedDelete` construisent et
détruisent les objets avec leur alignement ; `makeAlignedUnique<T>` fournit une
propriété RAII. Ne jamais libérer un bloc CySokl avec un allocateur sans rapport.

## Propriété partagée et nettoyage {#ownership}

```cpp
class Texture : public cysokl::RefCounted<Texture> {};
auto texture = cysokl::makeRef<Texture>();
cysokl::IntrusivePtr<Texture> other = texture;
```

`RefCounted<T>` utilise un compteur atomique ; `LocalRefCounted<T>` est réservé à
un thread. `IntrusivePtr<T>` contient un pointeur. Le dernier propriétaire détruit
l'objet via sa politique de destruction. Une racine utilisée polymorphiquement
nécessite un destructeur virtuel. Les cycles ne sont pas collectés : utiliser des
handles pour les relations sans propriété. Un compteur atomique ne rend pas les
champs de l'objet sûrs entre threads.

`CY_DEFER { cleanup(); };` exécute une action en sortie de portée. Un
`makeScopeGuard` nommé peut être désarmé après réussite. Les gardes s'exécutent en
ordre inverse de durée de vie ; les objets capturés doivent encore exister lors du nettoyage.
