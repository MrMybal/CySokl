---
id: troubleshooting
title: Dépannage
description: Résoudre les problèmes de paquet, d'état DLL, d'allocation et de capacité.
section: Guides
parent: overview
order: 90
sourceRevision: 1
---

## CMake ne trouve pas CySokl {#package}

Installer d'abord la bibliothèque. Faire pointer `CMAKE_PREFIX_PATH` vers la racine
de cette installation, pas vers ses headers. Elle doit contenir
`lib/cmake/CySokl/CySoklConfig.cmake`. Demander
`find_package(CySokl 0.2 CONFIG REQUIRED)` pour les API 0.2. Un consommateur qui se
configure et se lie à `CySokl::CySokl` confirme la découverte.

## Les noms diffèrent entre exécutable et plugin {#modules}

Vérifier si chaque DLL embarque sa propre copie statique de CySokl. Lier tous les
consommateurs à la même bibliothèque partagée et la déployer. Recompiler tous les
consommateurs avec des headers, ABI et niveaux cohérents. Les identifiants `Name`
sont locaux à l'instance propriétaire ; ne pas les relire depuis un fichier sauvegardé.

## Les hooks d'allocation sont refusés {#hooks}

`setAllocatorHooks` ne peut pas remplacer le tas après la première allocation.
Rechercher des `Name` statiques, conteneurs ou appels de démarrage qui allouent
avant leur installation. Installer les hooks plus tôt, supprimer l'initialisation
statique qui alloue, ou choisir `AllocatorRef` pour les conteneurs concernés.

## Un conteneur termine le processus ou un pointeur devient invalide {#container}

Utiliser les insertions `try*` pour une capacité fixe dont la saturation est prévue
et `find` pour une clé facultative. Vérifier les bornes. Réserver si utile, mais
respecter les invalidations dues aux effacements des tables et slot maps.
Conserver des handles plutôt que des pointeurs de `SlotMap`. Un panic pour manque
de mémoire n'est pas une erreur `Result` récupérable.

## Une fonction SIMD plante sur un autre ordinateur {#simd}

Retirer les options ISA propres à la machine du code général. Compiler les fonctions
spécialisées séparément et les sélectionner avec `activeCpuBackend()`, qui vérifie
le système autant que le CPU. Exercer le chemin scalaire avec
`CYSOKL_MAX_CPU_BACKEND=scalar`. Reconstruire la table de sélection après un
changement du plafond à l'exécution.

## Une vérification disparaît en Release ou Shipping {#checks}

`CY_ASSERT` peut ne pas évaluer son expression. Utiliser du code ordinaire pour les
actions indispensables, `CY_VERIFY` pour une condition toujours évaluée et
`Status`/`Result` pour les erreurs récupérables. Shipping omet aussi les rapports
ensure. `CY_PANIC` et les accès vérifiés `at()` restent fatals dans toutes les configurations.
