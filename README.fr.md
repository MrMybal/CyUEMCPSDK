# CyUEMCPSDK 0.7.4

[English](README.md) · [Manuel français](Documentation/Documentation.html#/fr/overview) · [English manual](Documentation/Documentation.html#/en/overview)
[Guide d’intégration 0.7.4 et réglages MCP communs](Docs/Implementation074.md) · [Prompt de mise à jour des plugins](Docs/UpdatePlugins074.md)


CyUEMCPSDK intègre **CyMCPSDK 0.8.0 et l’interface native CyUI Chat Lab** dans Unreal Editor sous Windows x64 et Linux x86_64. Les deux hôtes réutilisent les pages officielles Providers, Local MCP, Logs et Help, le Markdown et les pièces jointes. Une commande Unreal capture la vue active, l’éditeur Blueprint ou une autre fenêtre de l’éditeur. La version de l’intégration reste **0.7.4**.

Commencez par la [prise en main hors ligne](Documentation/Documentation.html#/fr/quickstart), suivez le [tutoriel de capture](Documentation/Documentation.html#/fr/capture), ou consultez le [dépannage](Documentation/Documentation.html#/fr/troubleshooting). Téléchargez/copiez le dossier `Documentation/` complet et ouvrez `Documentation.html` directement : l’affichage de fichier GitHub n’exécute pas le lecteur. Le manuel utilise **CyDoc 0.2.0** et possède deux éditions complètes anglaise et française. Dans l’assistant, **F1 → Open full manual** ouvre la copie voisine de la bibliothèque native propriétaire. Les guides sources détaillés ci-dessous conservent leurs adresses.

L’Editor Windows est validé sur huit versions Unreal. La bibliothèque native Linux passe ses tests ; modules Unreal Linux, presse-papiers et dialogues demandent encore une validation dans Unreal. Le binaire Linux actuel exige **glibc 2.38+ et OpenSSL 3**. [Plateformes et limites](Docs/Compatibility.md)

## Essayer la démonstration Windows UE 5.3

Compilez avec les outils C++ Visual Studio 2022, le SDK Windows, CMake 3.24+ et un paquet CMake libcurl statique Windows x64. Utilisez des checkouts voisins de [CyMCPSDK](https://github.com/MrMybal/CyMCPSDK) et [CyUI](https://github.com/MrMybal/CyUI), aux révisions du guide de compilation. Le SDK actuel est en 0.8.0. Sous Linux, utilisez [BuildNativeLinux.sh](Scripts/BuildNativeLinux.sh) ; voir les [prérequis et limites Linux](Docs/LinuxEditor.md). Adaptez les chemins à vos checkouts, libcurl et moteurs. [Compilation et provenance](Docs/SDK070.md)

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

La compilation réutilise un seul projet dans `Builds/UE5.3`. La démonstration ouvre le chat et fournit **Window → CyUI Assistant Demo**. Choisissez **Demo / Markdown (no AI)** pour un essai hors ligne, ou votre fournisseur dans **Providers** pour employer son modèle configuré. [Espace Chat Lab et capture](Docs/SDKWorkspace.md)

## Compiler la bibliothèque Editor Linux

Utilisez des checkouts SDK/CyUI propres aux révisions épinglées, un compilateur C++20, CMake 3.24+, Ninja, jq, libcurl statique PIC et SDL3 statique PIC 3.4+. Lancez la compilation native sous Linux :

```bash
SDL3_SOURCE_DIR=/path/to/SDL \
  bash Scripts/BuildNativeLinux.sh /path/to/CyMCPSDK /path/to/CyUI \
    -DCURL_ROOT=/path/to/static-curl -DSDL3_DIR=/path/to/static-sdl/lib/cmake/SDL3
```

La commande teste et prépare `Linux/libCyUEModel.so`, son manuel, son manifeste et ses notices. Compilez l’Editor du projet propriétaire avec le script Linux d’Unreal. L’intégration générée active Linux seulement si sa bibliothèque correspond aux révisions SDK/CyUI épinglées. [Compilation et installation Linux](Docs/LinuxEditor.md)

## Permissions et accès externe

Dans **Providers → votre fournisseur → Permissions and app tools**, activez **AI may use Unreal tools** puis créez un chat pour joindre les outils de l’éditeur. Dans **Local MCP**, choisissez le **MCP access profile**. Free autorise les modifications enregistrées. **Unreal mutation permission** contrôle le Python Editor de confiance et les modifications des profils contrôlés. [Permissions et configuration](Docs/SDK070.md#autorisations)

Utilisez le descripteur du PID d’éditeur voulu pour configurer MCP en HTTP local. **Free** est le profil par défaut et demande seulement l’URL. Token only et Protected ajoutent une variable de jeton de session pour les clients acceptant `${VAR}` dans les en-têtes HTTP.

```powershell
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-<pid>.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

La compilation native Windows place le CLI facultatif et le relais stdio dans `Reports/Tools` ; Linux les produit dans `Builds/NativeLinux`. Les paquets de plugins livrent la DLL ou le `.so` hôte et utilisent HTTP par défaut. Les fournisseurs compatibles découvrent les outils à la demande au-delà de 32. Les clients externes peuvent énumérer tous les outils de l’instance choisie. [CLI, MCP et découverte](Docs/SDK070.md#cli-et-mcp)

## Outils Editor et intégration dans un plugin

- [Réflexion C++ et édition étendue](Docs/ReflectionTools.md) : découverte des types et signatures, propriétés structurées, appels natifs et extensions Blueprint, matériaux et Niagara.
- [Assets et Blueprints](Docs/BlueprintTools.md) : inspection et modifications transactionnelles de graphes K2.
- [Niveaux, acteurs et Niagara](Docs/WorldNiagaraTools.md) : cartes, acteurs, composants, paramètres et piles Niagara.
- [Matériaux et instances](Docs/MaterialTools.md) : inspection de graphes, modifications de base et surcharges typées.
- [Outils spécialisés](Docs/SpecializedEditorTools.md) : PCG, AnimGraph, MetaSound, Cascade, SoundCue, Animation, Control Rig et Motion Design. [Disponibilité moteur/plugins](Docs/EditorSupports.md)

Embarquez le SDK dans un seul module Editor renommé du plugin avec `Scripts/EmbedEditor.ps1`. Chaque instance possède registre, connexion, réglages et API Python Unreal réfléchie facultative. Pour un produit existant, réutilisez les entrées de l’assistant et enregistrez ses opérations sous le plugin propriétaire. [Module Editor](Docs/NativeEditorModule.md) · [Projet existant](Docs/ProjectIntegration.md) · [Python Unreal intégré](Docs/UnrealPython.md) · [Architecture](Docs/Architecture.md)

## Compatibilité et paquets

Les bibliothèques de l’assistant sont réservées aux modules Editor Windows et Linux. Les produits embarqués conservent leurs plateformes Runtime, dont Linux/Android lorsqu’implémentées, sans lier ni distribuer ces bibliothèques dans les jeux. La validation Fab conserve les déclarations du produit et vérifie les compilations Runtime choisies. [Isolation Editor/Runtime](Docs/EditorRuntimeIsolation.md)

L’Editor Windows compile sur UE **4.27 et 5.2–5.8**, avec les vérifications interactives du SDK actuel sur UE 5.3.2. Les compilations Runtime du produit conservent Win64/Linux/Android sans dépendance à l’assistant. UE 5.0/5.1 restent non compilés localement et l’Editor Linux reste à valider. [Compatibilité et limites](Docs/Compatibility.md)

Compilez et préparez une seule version de moteur à la fois. Le ZIP de référence contient les deux dossiers de plugins, les binaires Unreal Windows correspondants, la version SDK et les empreintes dans `validation.json`. Il inclut la bibliothèque native Linux préparée, sans fournir de modules Unreal Linux compilés. [Compiler, préparer et installer](Docs/Compatibility.md)

Pour Fab, embarquez le SDK dans le plugin propriétaire et exécutez les contrôles du paquet source autonome pour chaque moteur annoncé. [Paquetage et déclarations Fab](Docs/Fab.md)

## Licence

Copyright (c) 2026 Cyberalien. CyUEMCPSDK est sous [MIT](LICENSE). Les distributions embarquées joignent les copyrights, licences SDK et notices des dépendances applicables. Le lecteur hors ligne [CyDoc](https://github.com/MrMybal/CyDoc/tree/9837f815cdaa67e3206f68e15d04f4700f040dbf) est sous MIT ; son texte complet et les notices des outils de génération sont dans `Documentation/DocData/`. [Licences](Docs/Licensing.md)

La [configuration 0.8.0](Docs/SDK080.md) ajoute les catégories, le grep natif paginé, Code Mode embarqué et un index documentaire activés par défaut avec des ressources lisibles explicites.
