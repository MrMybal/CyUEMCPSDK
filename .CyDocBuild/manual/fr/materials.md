---
id: materials
title: Matériaux et paramètres d’instance
description: Inspecter les expressions principales et modifier les paramètres typés sans conflit avec les changements d’aperçu.
section: Outils de l’éditeur
parent: editor-tools
order: 2
sourceRevision: 1
previous: world-niagara
next: specialized
---

## Inspecter avant de modifier {#inspect}

Utilisez les chemins d’objet complets. `ue_material_inspect` décrit les expressions principales, nœuds, ports, connexions et entrées racines du Material. `ue_material_instance_inspect` liste les valeurs scalaires, vecteurs RGBA et textures héritées/effectives et leurs éventuelles surcharges locales. Utilisez pagination et filtres pour les grandes réponses.

Appliquez ou abandonnez les changements en attente dans Material Editor puis fermez l’éditeur de l’asset avant d’utiliser les outils : son graphe d’aperçu pourrait entrer en conflit avec les modifications réelles.

## Modifier un paramètre d’instance {#instance}

Objectif : modifier un paramètre scalaire global existant. Prérequis : une Material Instance héritant de ce paramètre, le domaine Material disponible et l’autorisation voulue.

1. Inspectez l’instance et copiez le nom exact ainsi que le type du paramètre.
2. Appelez `ue_material_instance_edit` avec `action: set`, `type: scalar`, `parameter` et une `value` numérique.
3. Inspectez de nouveau : une surcharge locale doit apparaître. Utilisez `action: reset` avec les mêmes instance/type/paramètre pour rétablir l’héritage.
4. Vérifiez dans Unreal et sauvegardez explicitement. L’annulation utilise la transaction Editor lorsqu’elle est déclarée.

Les vecteurs utilisent un tableau RGBA `color` ; les textures, un asset `texture` compatible. Commutateurs statiques et couches sont hors de cet adaptateur.

## Graphe et compilation {#graph}

`ue_material_edit` couvre les types de nœuds de base, valeurs, déplacements, suppressions, connexions et déconnexions avec les identifiants inspectés. Appelez explicitement `ue_material_recompile`. Une demande de compilation ou des diagnostics vides ne prouvent pas la fin réussie des shaders. La recompilation est hors annulation. Material Functions, graphes imbriqués et HLSL personnalisé n’ont pas d’action dédiée ici.
