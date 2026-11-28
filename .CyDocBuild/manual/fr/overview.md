---
id: overview
title: CyUEMCPSDK dans Unreal Editor
description: Utiliser le chat natif, les captures et les outils Unreal depuis un plugin ou un client MCP.
section: Pour commencer
order: 0
sourceRevision: 20
previous:
next: quickstart
---

## Choisir son parcours {#workflows}

CyUEMCPSDK intègre l’interface native officielle CyUI Chat Lab et le service CyMCPSDK dans Unreal Editor. Choisissez votre fournisseur, joignez des captures de l’éditeur et appelez les outils enregistrés par le plugin propriétaire. Les développeurs peuvent embarquer l’intégration dans un seul module Editor au nom unique.

| Votre objectif | Point de départ |
| --- | --- |
| Installer un paquet adapté au moteur | [Installation](doc:installation) |
| Envoyer un premier message sans compte | [Prise en main](doc:quickstart#demo) |
| Configurer un véritable fournisseur | [Fournisseurs](doc:providers) |
| Montrer l’éditeur Unreal actif à un modèle | [Tutoriel de capture](doc:capture) |
| Inspecter ou modifier le projet | [Outils de l’éditeur](doc:editor-tools) |
| Connecter un client MCP externe | [Accès externe](doc:chat-lab#external) |
| Embarquer l’assistant dans un plugin existant | [Intégration Unreal](doc:unreal-integration) |
| Diagnostiquer un échec | [Dépannage](doc:troubleshooting) |

## Comprendre les composants {#modules}

```diagram
{"type":"flow","title":"Un registre commun d’opérations Unreal","description":"Le chat et les clients externes utilisent les mêmes opérations. Unreal exécute les traitements Editor sur son thread principal.","nodes":[{"id":"chat","label":"Chat Lab natif","x":0,"y":0},{"id":"mcp","label":"Client MCP externe","x":0,"y":150},{"id":"sdk","label":"Service CyMCPSDK et permissions","x":300,"y":70},{"id":"unreal","label":"Outils Unreal du plugin propriétaire","x":640,"y":70}],"edges":[{"from":"chat","to":"sdk"},{"from":"mcp","to":"sdk"},{"from":"sdk","to":"unreal"}]}
```

L’intégration est en version **0.7.2** et son SDK natif en **0.7.5**. CyUI affiche le chat dans Slate. Unreal apporte la capture de l’éditeur actif et l’autorisation de modification. Chaque plugin embarqué possède son service, son registre, ses réglages et son stockage de tâches. Les instances agissent sur les mêmes assets du projet.

## Périmètre et prérequis {#scope}

L’assistant appartient aux modules **Editor** Windows x64 et Linux x86_64. Les compilations Windows couvrent UE 4.27 et 5.2–5.8. UE 5.0/5.1 et l’éditeur Unreal Linux réel restent sans validation locale. La bibliothèque Linux actuelle exige glibc 2.38+ et OpenSSL 3. [Compatibilité](doc:compatibility)

L’assistant n’embarque ni modèle, ni compte fournisseur, ni Python externe, ni moteur de navigateur. Le Python intégré à Unreal est facultatif pour les scripts de confiance et exige toujours l’autorisation d’écriture Unreal. Les fonctions habituelles du produit restent accessibles sans configuration IA. Les fournisseurs, modèles et Unreal conservent leurs conditions propres. [Licences](doc:licenses)

## Lire ce manuel {#navigation}

Utilisez l’arbre par sujet ou la recherche **Ctrl+K**. Passez entre les éditions complètes anglaise et française en conservant la page et l’ancre. Les flèches en bas suivent le parcours conseillé. Les schémas s’agrandissent dans le lecteur et proposent une alternative textuelle ; **Échap** ferme l’agrandissement. **Mon espace** conserve favoris et notes si le stockage local est autorisé.

Ouvrez `Documentation.html` dans le dossier `Documentation/` complet. La lecture ne demande ni serveur ni Node.js. Dans l’assistant, **F1** ouvre Help ; **Open full manual** ouvre ce guide installé à la page [Chat Lab](doc:chat-lab).
