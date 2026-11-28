---
id: quickstart
title: Première conversation dans Unreal
description: Ouvrir la démonstration, envoyer un message hors ligne puis connecter un véritable fournisseur.
section: Pour commencer
parent: overview
order: 1
sourceRevision: 20
previous: overview
next: capture
---

## Ouvrir l’hôte Editor {#build}

Utilisez un [paquet correspondant à votre moteur](doc:installation), ou compilez la démonstration de référence. La compilation Windows demande les outils C++ Visual Studio 2022, le SDK Windows, CMake 3.24+ et un paquet CMake libcurl statique x64. Employez les révisions SDK/CyUI de [l’intégration Unreal](doc:unreal-integration#build).

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyImgui_Interface -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

Adaptez les chemins à vos installations. La démonstration ouvre l’assistant et fournit **Window → CyUI Assistant Demo**. Un produit embarqué fournit sa propre entrée ; le SDK n’ajoute pas de menu assistant global à tous les projets. [Installation Linux](doc:installation#linux)

## Essayer sans compte {#demo}

Objectif : vérifier la saisie et la réponse Markdown sans service IA. Prérequis : l’assistant est ouvert dans Unreal.

```steps
{"items":[{"title":"Choisir la démonstration locale","body":"Ouvrez Settings par la roue dentée. Dans **Providers**, sélectionnez **Demo / Markdown (no AI)** puis **Connect / New chat**.","result":"Le chat revient avec la connexion de démonstration.","troubleshooting":"Utilisez l’entrée du plugin propriétaire ou le menu de démonstration. Consultez [l’installation](doc:installation)."},{"title":"Envoyer un message court","body":"Saisissez `Bonjour` puis appuyez sur **Entrée**, ou cliquez sur **Send**. **Maj+Entrée** insère une ligne.","result":"Une réponse Markdown locale prédéfinie apparaît. Cela vérifie l’interface, pas l’accès à un compte IA."},{"title":"Connecter ensuite un véritable fournisseur","body":"Dans **Providers**, sélectionnez votre CLI installée ou votre API/service actif, choisissez son modèle réel puis **Connect / New chat**.","result":"L’état indique le transport et le modèle choisis. Une courte demande teste séparément la génération.","troubleshooting":"Lisez l’erreur d’origine dans **Logs**. Détection et connexion ne prouvent pas l’accès à la génération. [Vérifier le fournisseur](doc:troubleshooting#connection)"}]}
```

```image
{"id":"chat-overview","src":"assets/chat-lab-fr.png","alt":"Chat Lab autonome du SDK illustrant les commandes de démonstration réutilisées dans Unreal ; ceci n’est pas une capture Unreal","controls":"minimal"}
```

Cette capture conservée du SDK explique les commandes communes. Unreal ajoute son icône de capture juste avant la roue dentée Settings. [Tutoriel de capture](doc:capture)

## Langue et aide {#language}

Dans **Providers → Appearance**, choisissez **English** ou **Français** et un thème CyUI. Reconnectez la démonstration pour produire un nouvel exemple dans cette langue. Changer la langue de l’interface ne traduit pas les messages existants.

Appuyez sur **F1**, puis **Open full manual** pour le lecteur hors ligne. Conservez le manuel complet à côté de la bibliothèque native. [Aide absente](doc:troubleshooting#help)
