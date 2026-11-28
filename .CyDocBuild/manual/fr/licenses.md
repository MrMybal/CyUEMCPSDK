---
id: licenses
title: Licences et composants
description: Comprendre la licence MIT de l’intégration et les conditions propres à Unreal, aux fournisseurs et aux composants.
section: Aide
parent: overview
order: 10
sourceRevision: 20
---

## CyUEMCPSDK et CyMCPSDK {#sdk}

Copyright © 2026 Cyberalien. CyUEMCPSDK et CyMCPSDK sont sous MIT. Conservez les textes complets de copyright et de permission avec les copies redistribuées. Un produit embarqué conserve sa licence. Unreal Engine et les fournisseurs gardent leurs conditions propres.

Les distributions conservent les textes du SDK et des composants dans `LICENCES/` à la racine. Le manuel fournit `CyUEMCPSDK-MIT.txt`, `CyMCPSDK-MIT.txt` et `CyDoc-MIT.txt` dans DocData. [Sources de l’intégration](https://github.com/MrMybal/CyUEMCPSDK)

## Composants et périmètre {#components}

| Composant | Conditions | Rôle |
| --- | --- | --- |
| CyMCPSDK, nlohmann/json, cpp-httplib, PicoSHA2 | MIT | Service, JSON, transport local et vérification |
| libcurl et dépendances TLS | Licence curl et notices applicables | HTTP(S) natif |
| CyUI, Dear ImGui, MD4C, miniz | MIT | Chat natif et documents |
| Lexilla, Scintilla, propriétés SciTE | Notices permissives fournies | Coloration |
| JetBrains Mono | SIL OFL 1.1 | Police native incorporée |
| SDL3, backend ImGui SDL3, stb | zlib / MIT / option MIT | Affichage et images Linux |
| Runtime GCC | GPL avec GCC Runtime Library Exception et notices applicables | Composants Linux liés statiquement |
| CyDoc 0.2.0 | MIT | Lecteur hors ligne |
| marked, PrismJS, esbuild | MIT | Génération du manuel ; notices jointes à l’export |

Services IA, paquets CUDA, moteurs locaux et modèles conservent leurs comptes, licences et prérequis matériels. Cette mise à jour documentaire n’embarque ni modèle ni runtime GPU. Consultez les notices intégrales du paquet pour ses composants réels.
