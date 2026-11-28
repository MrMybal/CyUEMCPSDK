---
id: permissions
title: Permissions Unreal et fournisseur
description: Distinguer les identifiants réseau, les modifications Editor, le Python de confiance et l’accès aux fichiers.
section: Chat et connexions
parent: chat-lab
order: 3
sourceRevision: 20
previous: providers
next: editor-tools
---

## Choisir le profil d’accès Unreal {#policy}

Dans **Local MCP**, choisissez le profil de cette intégration :

| Profil | Connexion externe | Modifications Unreal enregistrées |
| --- | --- | --- |
| Free (par défaut) | URL | Autorisées |
| Local controlled | URL | Exigent l’autorisation de modification Unreal |
| Token only | URL et jeton | Autorisées |
| Protected | URL et jeton | Exigent l’autorisation de modification Unreal |

**Unreal mutation permission → Allow controlled Unreal edits and trusted Python** démarre désactivée pour chaque service. Elle contrôle les modifications des profils contrôlés et **tout Python de confiance**, y compris avec Free et Token only. Elle concerne le plugin propriétaire, pas toutes les copies embarquées.

Les validations métier restent actives. Consultez les capacités pour l’annulation et la sauvegarde. Les modifications ordinaires de graphes et d’acteurs utilisent des transactions et marquent le contenu modifié. Compilation, changements de carte et sauvegarde peuvent ne pas être annulables. [Parcours de modification](doc:editor-tools#workflow)

## Liaison IA et permissions du fournisseur {#agents}

Activez **AI may use Unreal tools** pour le fournisseur choisi puis créez un chat. Cela ne remplace pas les contrôles du registre. **Allow project file editing** demande au fournisseur des actions plus larges sur les fichiers ; lui et le système appliquent leurs propres règles. Le mode sans restriction d’un agent est distinct de l’autorisation Unreal.

L’activation des domaines modifie immédiatement le registre. Une nouvelle conversation actualise les outils joints. Annuler peut arrêter un appel en attente, sans annuler une opération déjà exécutée.

## Authentifier l’instance choisie {#network}

HTTP local refuse les requêtes portant un Origin de navigateur. Les profils à jeton ajoutent l’authentification de session ; ceux à URL seule permettent aux programmes locaux d’appeler les opérations autorisées. Choisissez le PID d’éditeur voulu. L’identité ne passe jamais par les arguments métier.

```powershell
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-<pid>.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -LiteralPath $Connection -Raw | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Remplacez `<pid>` par le véritable PID. Redémarrez l’écoute après un changement d’exigence de jeton puis utilisez son descripteur courant. Gardez privés descripteurs, jetons, historiques et clés d’API. [Accès externe](doc:chat-lab#external)
