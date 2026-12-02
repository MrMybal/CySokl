---
id: identity
title: Noms, UUID, hachage et handles
description: Choisir les identifiants persistants et les clés locales au processus.
section: Référence
parent: overview
order: 50
sourceRevision: 1
---

## Noms internés {#name}

```cpp
cysokl::Name name("Skeleton.Spine");
std::string_view text = name.view();
auto setting = cysokl::Name("R.SHADOW.QUALITY", cysokl::NameCase::Insensitive);
```

`Name` est un identifiant de quatre octets trivialement copiable. Les identifiants
se comparent en temps constant. Le processus conserve chaque chaîne une seule fois ;
les vues restent valides jusqu'au déchargement de leur bibliothèque CySokl. La
recherche d'une chaîne existante est sans verrou ; l'insertion est synchronisée.
La conversion de casse est limitée à l'ASCII ; la première graphie enregistrée est
canonique. `Name::find` n'insère rien. Le stockage interné ne fait que croître.

Persister le texte, jamais l'identifiant ni `Name::hash()`. `Name::fromId` est
valide uniquement dans l'instance de bibliothèque qui a créé l'identifiant.
Utiliser la [liaison partagée](doc:integration#linkage) si les identifiants traversent les plugins.

## UUID {#uuid}

```cpp
const auto random = cysokl::Uuid::generateV4();
const auto asset = cysokl::Uuid::generateV5(
    cysokl::Uuid::kNamespaceUrl, "/Game/Rock");
auto parsed = cysokl::Uuid::parse(asset.toString());
```

`Uuid` occupe 16 octets. La version 4 utilise le générateur cryptographique du
système ; la version 5 dérive un UUID SHA-1 déterministe d'un espace de noms et
d'un nom. `parse` renvoie un `Result<Uuid>` ; `toString` alloue une chaîne, tandis
que `toChars` renvoie un tampon intégré. L'entrée accepte les formes canonique,
avec accolades, URN et sans tirets.

## Hachage et identité des types {#hash}

`xxh64` et `fnv1a32/64` produisent des hachages portables et persistables. Les
surcharges prenant une vue de chaîne permettent l'évaluation constante.
`Xxh64Stream::update` et `digest` correspondent au hachage XXH64 en un appel. Pour
hacher un littéral avec une graine, utiliser `xxh64(std::string_view("Rock"), seed)` :
les surcharges ambiguës littéral/longueur sont supprimées. Ces hachages ne sont pas cryptographiques.

`hashOf` utilise une méthode `hash()`, le contenu d'une chaîne, les valeurs
arithmétiques/pointeurs ou `std::hash`, selon le type. `hashOfAll` combine des champs
ordonnés. Les hachages de pointeurs et d'identifiants internés restent locaux au processus.

`typeId<T>()` hache le nom du type à la compilation, sans RTTI. Les noms par défaut
dépendent du compilateur. Pour persister cet identifiant, déclarer
`CY_STABLE_TYPE_NAME(game::Transform, "Game.Transform");` à portée globale dans un
header visible de tous les consommateurs. `TypeInfo` expose aussi nom, taille et alignement.

## Handles générationnels {#handles}

`GenHandle<Tag>` ou `GenHandle64<Tag>` distinguent les types de handles sans
rapport. `HandlePool<Handle>` alloue des emplacements pour un stockage externe ;
`SlotMap<Handle, T>` possède des valeurs denses. Une ancienne génération échoue à
la recherche. Si le compteur de génération doit boucler, l'emplacement est retiré.
Les handles décrivent un pool propriétaire ; ce ne sont pas des identifiants
globaux ou persistants de ressources.
