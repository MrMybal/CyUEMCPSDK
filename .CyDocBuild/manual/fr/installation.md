---
id: installation
title: Installer ou compiler l’intégration Editor
description: Choisir un paquet Unreal adapté, préserver les données du projet et conserver l’aide avec sa bibliothèque native.
section: Pour commencer
parent: overview
order: 0
sourceRevision: 1
previous: overview
next: quickstart
---

## Installer un paquet adapté {#windows}

1. Choisissez un paquet pour la version et l’identifiant de build exacts du moteur. Fermez Unreal avant de remplacer les plugins.
2. Sauvegardez les dossiers de plugins existants. Préservez `Content`, `Config` et `Saved` du projet.
3. Pour le paquet de référence, copiez `CyUEMCPSDK/` et `CyUEMCP/` dans `Plugins/`, activez **CyUEMCP** puis redémarrez. Un produit embarqué utilise son plugin existant.
4. Ouvrez l’assistant depuis le produit propriétaire. La démonstration source fournit **Window → CyUI Assistant Demo**. Essayez la [conversation hors ligne](doc:quickstart#demo).

Une DLL Unreal ne couvre pas toutes les versions du moteur. Les modules Unreal compilés de référence sont uniquement Windows. Pour une compilation locale, `Scripts/Install.ps1` vérifie le moteur et les empreintes natives avant copie. [Compilation](doc:unreal-integration#build)

## Prérequis Linux {#linux}

La bibliothèque native préparée `libCyUEModel.so` vise Linux x86_64 avec glibc 2.38+ et OpenSSL 3. Elle ne fournit pas de modules Unreal Linux compilés. Compilez l’Editor du projet propriétaire avec les outils Linux d’Unreal. L’éditeur Linux réel, le presse-papiers et les dialogues du bureau restent sans validation locale.

Pour compiler la bibliothèque native sous Linux, utilisez les checkouts SDK/CyUI propres aux révisions épinglées, C++20, CMake 3.24+, Ninja, jq, libcurl statique PIC et SDL3 statique PIC 3.4+ :

```bash
SDL3_SOURCE_DIR=/path/to/SDL \
  bash Scripts/BuildNativeLinux.sh /path/to/CyMCPSDK /path/to/CyUI \
    -DCURL_ROOT=/path/to/static-curl -DSDL3_DIR=/path/to/static-sdl/lib/cmake/SDL3
```

Ces chemins sont des exemples à remplacer par vos paquets installés. [Limites par plateforme](doc:compatibility)

## Conserver l’aide hors ligne {#help}

Gardez le dossier `Documentation/` complet à côté de la bibliothèque native dans `Source/ThirdParty/CyMCPSDK/Win64/` ou `Linux/`. Les intégrations générées renomment le dossier SDK et la bibliothèque Windows. Help/F1 utilise ce manuel adjacent ; joignez DocData et DocAI.md au HTML. La lecture ne demande ni Node.js, ni Python, ni moteur de navigateur embarqué, ni serveur.
