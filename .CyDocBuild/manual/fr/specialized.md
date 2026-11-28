---
id: specialized
title: Domaines spécialisés de l’éditeur
description: Comprendre le périmètre des adaptateurs PCG, animation, audio, RigVM et Motion Design.
section: Outils de l’éditeur
parent: editor-tools
order: 3
sourceRevision: 1
previous: materials
next: troubleshooting
---

## Choisir le bon adaptateur {#domains}

Ces familles possèdent leurs propres schémas ; n’utilisez pas les modifications K2 ordinaires. Interrogez `ue_supports_list` puis consultez le schéma et les capacités actuelles de chaque opération avant modification.

| Identifiant | Périmètre et prérequis |
| --- | --- |
| `pcg` | UE 5.2+, plugin PCG : nœuds, connexions typées et réglages Density Filter |
| `anim_graph` | Graphes de pose, Sequence Players, liens et diagnostics de compilation |
| `metasound` | Plugin Metasound : nœuds DSP, connexions et valeurs primitives |
| `cascade` | LOD d’émetteurs, durée, activation et piles Lifetime ; Cascade devient un plugin à partir d’UE 5.6 |
| `sound_cue` | Graphes Cue, lecteurs de sons, liens et mixage |
| `animation` | Vitesse d’animation et notifications nommées sur la chronologie |
| `control_rig` | Plugin ControlRig : graphes d’unités RigVM, liens, valeurs de broches et demande de compilation VM |
| `motion_design` | UE 5.4+, plugin Avalanche/MotionDesign : séquences de scène, pistes, plages et clés de transformation |

## Vérifier dans l’éditeur concerné {#verify}

La disponibilité dépend du moteur, de l’adaptateur compilé, du plugin activé et de la préférence de l’intégration. Une permission ne crée pas de fonction manquante. Inspectez les identifiants avant et après, lisez les résultats de compilation lorsque nécessaire et sauvegardez explicitement. Les métadonnées de transaction décrivent les limites d’annulation.

Une opération structurelle réussie ne prouve ni l’apparence, ni la simulation de particules, ni le rendu audio. Vérifiez le contenu dans son véritable éditeur Unreal. Les outils métier du plugin peuvent étendre ces adaptateurs limités via le registre propriétaire. [Intégration](doc:unreal-integration#register)
