---
id: capture
title: Capturer un éditeur Unreal
description: Joindre une image de vue, Blueprint ou Material et la vérifier avant l’envoi.
section: Pour commencer
parent: quickstart
order: 0
sourceRevision: 1
previous: quickstart
next: chat-lab
---

## Objectif et prérequis {#prepare}

Objectif : envoyer la fenêtre Unreal visible en pièce jointe. Ouvrez l’assistant et la fenêtre Level Editor, Blueprint, Material ou autre voulue. La démonstration locale vérifie les pièces jointes sans compte ; choisissez un modèle acceptant les images pour une véritable analyse visuelle.

## Capturer et envoyer {#steps}

```steps
{"items":[{"title":"Activer l’éditeur à montrer","body":"Cliquez sur la fenêtre Unreal normale qui contient la vue ou le graphe. Disposez les panneaux visibles selon le besoin.","result":"Cette fenêtre devient la cible mémorisée. Les menus et fenêtres autonomes de l’assistant sont exclus."},{"title":"Préparer l’image","body":"Revenez à l’assistant puis cliquez sur l’icône d’image juste avant la roue dentée Settings, dans la ligne d’état inférieure.","result":"La fenêtre de l’éditeur entièrement rendue apparaît dans les pièces jointes en attente. Rien n’est encore envoyé.","troubleshooting":"Réactivez l’éditeur voulu et recommencez. Un panneau assistant intégré utilise sa fenêtre propriétaire."},{"title":"Vérifier puis soumettre","body":"Inspectez l’image en attente et supprimez-la si nécessaire. Rédigez votre question et envoyez explicitement le message.","result":"La pièce jointe entre dans la conversation SDK. Ouvrez son lecteur pour l’examiner. La démonstration répond par un texte fixe ; la prise en charge des images par un vrai modèle est distincte."}]}
```

## Conservation des fichiers {#storage}

Les captures utilisent le dossier privé de la tâche de conversation. Après copie du fichier soumis par le SDK, les captures préparées inutilisées sont supprimées. Les captures en attente restent jusqu’à l’envoi, au retrait ou à la fermeture de la vue. Fichiers originaux, historiques, exports et assets intégrés au projet sont préservés. Une capture ne lit pas d’autre application du bureau et ne modifie pas le projet.

[Pièces jointes et historique](doc:conversations#attachments) · [Mauvaise cible](doc:troubleshooting#connection)
