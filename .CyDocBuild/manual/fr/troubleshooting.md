---
id: troubleshooting
title: Dépanner l’assistant
description: Diagnostiquer connexions, interruptions, outils indisponibles, captures et aide locale.
section: Aide
parent: overview
order: 9
sourceRevision: 20
previous: specialized
next:
---

## Échecs de connexion et de génération {#connection}

| Symptôme | Vérification | Correction et signe de réussite |
| --- | --- | --- |
| Fournisseur non détecté | Exécutable et environnement hérité par Unreal | Renseignez l’exécutable réel ou relancez Unreal après modification du PATH. Detect again doit le trouver. |
| Authentification demandée | Compte du fournisseur choisi | Terminez Sign in et reconnectez-vous. Testez ensuite séparément la génération. |
| Modèle refusé | Explication d’origine dans Logs/la réponse échouée | Choisissez un modèle disponible pour ce compte et reconnectez-vous. Une courte demande doit produire une vraie réponse. |
| Aucun modèle local | Adresse, service actif et catalogue | Configurez et démarrez le service séparément. Refresh model catalogue doit présenter les identifiants réels. |
| Outils Unreal absents | Liaison des outils, domaine disponible, chat actif | Activez AI may use Unreal tools, interrogez `ue_supports_list`, créez un chat. Les opérations disponibles doivent apparaître. |
| Modification refusée | Profil et Unreal mutation permission | Activez l’autorisation de l’intégration voulue si nécessaire. Python l’exige avec tous les profils. Vérifiez les effets avant de retenter. |
| Client MCP déconnecté | PID, écoute active, URL et jeton actuels | Utilisez le descripteur courant et redémarrez après changement de jeton. Énumérez les outils de l’instance voulue. |
| Mauvais éditeur capturé | Dernière fenêtre Unreal normale active | Activez la vue ou l’asset voulu, revenez au chat et refaites la capture. Inspectez l’image avant l’envoi. |

Utilisez **Copy log** ou **Open log file** pour garder le diagnostic exact. Une démonstration ou une CLI détectée ne prouve pas la génération avec un compte réel. [Fournisseurs](doc:providers) · [Permissions](doc:permissions)

## Conversations interrompues {#interrupted}

`Cancelled` indique une interruption ; `UnexpectedEOF`, une fin de flux inattendue. Conservez le texte partiel, reconnectez-vous explicitement et décidez de la suite. Le SDK ne rejoue pas automatiquement les demandes ou opérations exécutées. Annulez séparément une modification Editor si sa capacité le permet.

`SessionInvalid` signifie que la session native exacte n’a pas repris ; conservez son historique. `ContextTooLarge` peut indiquer la limite de contexte du modèle ou la limite mémoire par message du SDK ; réduisez les pièces jointes ou créez un chat. L’échec de stockage est distinct de la réussite de génération. [Historique](doc:conversations)

## Aide absente ou incomplète {#help}

F1 ouvre Help ; **Open full manual** cherche `Documentation/Documentation.html` à côté de la bibliothèque native propriétaire (`CyUEModel.dll`, DLL renommée ou `libCyUEModel.so`). Restaurez le dossier Documentation **complet** du paquet correspondant, avec DocData. Ouvrez le HTML directement : arbre, recherche, langues et images doivent fonctionner sans serveur ni Node.js.

Si les styles ou images manquent, vérifiez que le paquet conserve DocData à sa place. Les notes dépendent de la politique de stockage local du navigateur. Presse-papiers, dialogues et ouverture du navigateur dans l’éditeur Linux demandent encore une validation sur la cible. [Installation](doc:installation) · [Compatibilité](doc:compatibility)
