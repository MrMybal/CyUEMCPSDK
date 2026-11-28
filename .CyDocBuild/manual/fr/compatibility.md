---
id: compatibility
title: Plateformes et éditeurs pris en charge
description: Choisir un moteur et distinguer les cibles compilées du comportement Editor validé.
section: Aide
parent: overview
order: 8
sourceRevision: 1
---

## Périmètre des plateformes {#platforms}

CyUEMCPSDK 0.7.2 embarque CyMCPSDK 0.7.5. Les sources visent UE 4.27 et 5.0–5.8. Recompilez les modules Unreal pour chaque moteur, plateforme et identifiant de build.

| Cible | Éléments disponibles et limites |
| --- | --- |
| Windows x64, UE 4.27.2 et 5.2.1–5.8.3 | Compilation sur les huit moteurs installés ; les vérifications interactives Editor du SDK actuel concernent UE 5.3.2 |
| UE 5.0/5.1 | Cibles sources ; moteurs indisponibles localement, non compilés |
| Bibliothèque native Linux x86_64 | Tests natifs réussis ; glibc 2.38+ et OpenSSL 3 requis |
| Unreal Editor Linux | Modules réels, presse-papiers, dialogues et comportement hôte à valider |
| Runtime produit Win64/Linux/Android | Le produit conserve ses plateformes. Les bibliothèques de l’assistant sont réservées à l’Editor et exclues des jeux/serveurs |

Une compilation ne prouve ni l’apparence des matériaux, ni le rendu audio, ni le fonctionnement de chaque fournisseur/modèle. Une réponse locale de test ne vérifie pas les droits d’un compte.

## Détecter les outils disponibles {#supports}

`ue_supports_list` indique pour chaque domaine son implémentation, son adaptateur compilé, l’activation demandée, l’éligibilité du moteur et l’état du plugin. Lisez `available` et sa raison. `ue_support_set_enabled` change la préférence d’une intégration et exige son autorisation de modification enregistrée. Redémarrez et recompilez après un changement de plugins moteur ; créez un chat après une évolution du catalogue.

PCG exige UE 5.2+, Motion Design UE 5.4+, et les familles facultatives leurs plugins moteur. Une préférence de domaine n’est pas un bac à sable : l’inspection générique et le Python de confiance ont leurs capacités propres. [Outils Editor](doc:editor-tools) · [Domaines spécialisés](doc:specialized)
