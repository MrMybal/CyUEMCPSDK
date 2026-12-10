---
id: unreal-integration
title: Embarquer l’assistant dans votre plugin
description: Compiler les composants épinglés, générer un seul module Editor isolé et réutiliser les outils du produit.
section: Développeurs de plugins
order: 5
sourceRevision: 4
previous: overview
next: integration
---

## Compiler les composants natifs épinglés {#build}

CyUEMCPSDK 0.7.4 épingle CyMCPSDK 0.8.0 à `ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5` et CyUI à `03efee03aaae4fc21321db2ef2808c2301107070`. `Resources/Native/Versions.json` consigne versions, révisions et empreintes de l’interface réelles. Utilisez des checkouts amont propres, sans modifier ni dupliquer leur interface pour l’hôte.

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
```

Employez VS 2022 C++, le SDK Windows, CMake 3.24+ et libcurl statique x64. Le premier script exécute les CTests natifs. Le second compile l’hôte Unreal ; compilez délibérément chaque moteur annoncé. Les scripts réutilisent un projet de validation : préparez le paquet du moteur courant avant de recompiler pour un autre. [Prérequis Linux](doc:installation#linux)

## Générer un module Editor propriétaire {#embed}

Sauvegardez le produit existant dans le contrôle de version et préservez ses fonctions et sa licence. Pour un plugin possédant déjà son `.uplugin` :

```powershell
./Scripts/EmbedEditor.ps1 -PluginPath D:/MyProject/Plugins/MyPlugin -Prefix MyPluginAI
```

La commande crée `MyPluginAIEditor`, des noms C++/Python réfléchis préfixés uniques, ressources, bibliothèques et notices dans le plugin propriétaire. Les arbres déjà générés et collisions avec les plugins voisins sont refusés. Adaptez une intégration existante sur place plutôt que de la dupliquer. Le produit embarqué ne dépend pas des plugins SDK de référence séparés.

Conservez les fonctions métier dans les modules existants du produit. Les modules Runtime ne doivent dépendre ni des en-têtes ni des bibliothèques de l’assistant. Limitez les dépendances facultatives à Editor Win64/Linux et préservez les plateformes Runtime du produit. Distribuez `LICENCES/` à la racine avec les textes complets du SDK et des composants.

## Enregistrer les outils et ouvrir la vue {#register}

Enregistrez des adaptateurs typés des opérations métier existantes dans `FMyPluginAIMCPCoreModule::Get().Registry`, puis appelez `RefreshOperations()` du runtime après évolution du catalogue. Réutilisez l’entrée assistant/menu/toolkit et les services du produit ; n’ajoutez ni assistant ni installateur en double. L’intégration générée n’enregistre pas de menu assistant global générique.

Exécutez les traitements touchant Unreal sur le thread principal. Les schémas décrivent les arguments métier, jamais l’identité authentifiée. Précisez annulation/sauvegarde, utilisez des transactions lorsque pertinent et préservez les assets intégrés lors du nettoyage des tâches. L’API facultative `unreal.MyPluginAIEditorTools.call_tool` utilise l’interpréteur Unreal ; `ue_python_execute` de confiance exige toujours l’autorisation Unreal.

La [référence C++ du SDK](doc:integration) explique les API sous-jacentes et des exemples autonomes. Dans Unreal, le registre propriétaire et l’hôte Chat Lab officiel complet sont déjà fournis ; ne reconstruisez pas d’interface réduite pour les fournisseurs, réglages ou médias.

## Connecter les clients et préserver les données {#external}

Choisissez le descripteur courant de l’intégration propriétaire. Suivez [la configuration du profil](doc:permissions#network) et utilisez `WriteMCPConfig.ps1` : il écrit une référence de variable d’environnement si nécessaire, pas le secret. Le relais/CLI facultatif de développement se trouve dans `Reports/Tools` sous Windows et le répertoire de compilation natif sous Linux, hors des paquets de plugins.

```powershell
$Relay = './Reports/Tools/CyUEMCPRelay.exe'
& $Relay --editor $Connection list
& $Relay --editor $Connection describe ue_assets_search
```

Définissez `$Connection` avec le descripteur voulu. Chaque plugin généré possède son service, ses permissions, profils et espaces de tâches. Chaque conversation possède sa session fournisseur. Préservez Saved à la mise à jour. Exportez les fichiers de tâche avant de la terminer. [Propriété des fichiers](doc:editor-tools#ownership)

## Distribuer l’aide avec la bibliothèque {#help}

Joignez le dossier Documentation généré complet à chaque DLL/`.so`. Les compilations natives copient le manuel de cette application ; l’intégration et le paquetage le conservent avec la bibliothèque. L’aide SDK inchangée crée une URL de fichier encodée vers `#/en/chat-lab` ou `#/fr/chat-lab`. Gardez ces adresses et l’arborescence stables.
