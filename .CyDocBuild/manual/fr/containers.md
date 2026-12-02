---
id: containers
title: Choisir et utiliser les conteneurs
description: Stockage, capacité, invalidation et contrats de concurrence.
section: Référence
parent: overview
order: 30
sourceRevision: 1
---

## Choisir le stockage {#choose}

| Type | Stockage et contrat utile |
| --- | --- |
| `Vector<T>` | Tableau dynamique sur le tas ; alias de `SmallVector<T, 0>` |
| `SmallVector<T, N>` | N éléments intégrés, puis stockage sur le tas |
| `FixedVector<T, N>` | Capacité intégrée fixe ; aucune allocation |
| `HashMap<K, V>` / `HashSet<K>` | Adressage ouvert à plat ; charge maximale de 3/4 |
| `SlotMap<Handle, T>` | Valeurs denses adressées par handles générationnels |
| `RingBuffer<T>` | File à deux extrémités extensible ; historique borné avec écrasement |
| `SpscRingBuffer<T>` | Capacité fixe, exactement un producteur et un consommateur |
| `FixedBitset<N>` / `DynamicBitset` | Bits intégrés / 128 premiers bits intégrés, puis tas |
| `Span<T>` | Vue sans propriété ; ne prolonge pas la durée de vie du propriétaire |

Les conteneurs détruisent leurs éléments et préservent leur alignement. La mémoire
sur le tas passe par la [politique d'allocation](doc:memory#policies), jamais par un
appel direct du conteneur à `operator new`. Un échec d'allocation est fatal. Les
conteneurs nécessitent une synchronisation externe, sauf la file au contrat
explicite d'un producteur et d'un consommateur.

## Tableaux {#arrays}

```cpp
cysokl::SmallVector<int, 4> values = {1, 2};
values.push_back(values[0]);
values.reserve(32);
values.eraseUnordered(0);

cysokl::FixedVector<int, 2> budget;
bool accepted = budget.tryPushBack(7);
```

`at()` vérifie les bornes dans toutes les configurations ; `operator[]` les vérifie
en debug. Dépasser la capacité d'un `FixedVector` avec une insertion ordinaire est
fatal ; utiliser les méthodes `try*` si la saturation est prévue. Une croissance
dynamique invalide les pointeurs d'éléments. `eraseUnordered` remplace l'élément
effacé par le dernier. `SmallVector::shrink_to_fit()` peut revenir au stockage
intégré. La croissance copie les éléments si nécessaire pour conserver la garantie
forte d'exception lorsque leurs opérations peuvent lever une exception.

## Tables de hachage et ensembles {#hash-map}

```cpp
cysokl::HashMap<cysokl::Name, int> counts;
counts.insert(cysokl::Name("Rock"), 1);
counts.insertOrAssign(cysokl::Name("Rock"), 2);
if (int* count = counts.find(cysokl::Name("Rock"))) ++*count;
```

`insert` conserve la valeur existante ; `insertOrAssign` la remplace. `find` renvoie
un pointeur ou `nullptr` ; `at` sur une clé absente est fatal. `tryEmplace` construit
uniquement si l'insertion réussit. Le `Hasher` par défaut accepte noms, UUID,
handles, identifiants de types, chaînes et types arithmétiques. Les recherches sur
clés chaîne acceptent les vues sans chaîne temporaire. Ajouter une méthode `hash()`
à un type de clé personnalisé.

Une croissance et chaque effacement invalident pointeurs, références et itérateurs.
Les entrées doivent être déplaçables sans exception. L'ordre d'itération n'est pas
spécifié ; les prédicats `eraseIf` doivent rester sans effet de bord, car certaines
entrées conservées peuvent être visitées deux fois.

## Handles, files et bits {#queues}

`SlotMap::emplace` fournit un handle et `find(handle)` le résout. L'effacement
invalide ce handle et déplace le dernier élément dense ; ne pas conserver de
pointeurs entre insertions ou effacements. Les générations épuisées retirent leurs emplacements.

`RingBuffer::pushBackOverwrite` abandonne la valeur la plus ancienne si la file est
pleine, sans agrandir. Pour `SpscRingBuffer`, le producteur utilise
`tryPush`/`tryEmplace` ; le consommateur utilise `tryPop`, ou `front()` puis
`popFront()`. Les tailles approximatives ne réservent aucune donnée et ne
remplacent pas le protocole producteur/consommateur.

Les bitsets proposent `set/reset/flip/test`, des requêtes globales, des opérations
bit à bit et l'itération `setBits()`. `BasicDynamicBitset<A>` sélectionne un
allocateur explicite ; `DynamicBitset` utilise `GlobalAllocator`.
