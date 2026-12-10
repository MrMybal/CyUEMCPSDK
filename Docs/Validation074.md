# Validation locale CyUEMCPSDK 0.7.4

Vérifications effectuées le 11 décembre 2026. CyMCPSDK reste à 0.8.0 (`ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5`), CyUI à 1.3.0 (`03efee03aaae4fc21321db2ef2808c2301107070`), CyInsightLib à 0.1.1 (`bc844721f2c1be0d037cc506be4f7d0d921329a4`). Les sources amont n’ont pas été modifiées.

## Tests natifs

| Configuration | Suites réussies | Échecs |
| --- | --- | --- |
| Windows, Code Mode et CyInsight compilés | 24 | 0 |
| Linux x86_64, Code Mode et CyInsight compilés | 25 | 0 |
| Windows sans Code Mode ni CyInsight | 22 | 0 |

Ces suites ont été exécutées en parallèle. Le nouveau test `unreal_mcp_lifecycle` vérifie la persistance du choix, son application à la prochaine initialisation, les commandes idempotentes, l’isolation des instances, l’annonce réseau réelle, la lecture de l’identité sans jeton, l’accès via stdio, l’annulation coopérative d’un appel actif lors de Stop et le maintien du runtime en cas d’erreur de publication. Une publication ratée ne supprime pas le chemin préexistant. La suite UI native vérifie également que créer des chats ne relance pas le listener arrêté.

Le Linux natif a été compilé et lié normalement avec CMake/Ninja sur le système de fichiers Linux, à partir de copies identiques des sources finales, afin d’éviter les coûts d’E/S du volume Windows monté. curl 8.23.0 et SDL3 3.4.2 sont statiques/PIC ; le manifeste contient les empreintes des bibliothèques. La dépendance minimale glibc 2.38 a été vérifiée sur l’ELF. Le manuel et les notices sont présents aux côtés des bibliothèques.

## Unreal Editor

UE 5.3.2 a exécuté : 1 test de préréglage par défaut, 19 tests de régression, 6 sans Python, 1 chaîne Code Mode, 1 test de réglages MCP avec capture Slate et 1 parcours Chat Lab rendu avec fournisseur localhost déterministe. Aucun échec fonctionnel. Le test de réglages réussit avec un avertissement dû à la lecture de la préférence encore absente pour en sauvegarder l’état initial.

Le panneau a été inspecté sur sa capture réelle `Builds/UE5.3/Saved/Automation/CyUEMcpSettings.png`. Les contrôles, l’adresse, le nom plugin/projet/PID et les chemins moteur sont visibles. La section de Project Settings et son widget partagé sont testés. Les permissions restent identiques après les commandes de cycle de vie.

Les huit moteurs installés ont compilé le plugin de référence et les deux modules embarqués aux noms distincts : 4.27.2, 5.2.1, 5.3.2, 5.4.4, 5.5.4, 5.6.1, 5.7.4 et 5.8.3. La matrice est dans `Reports/SDK074-Matrix.json` ; le projet est laissé sous UE 5.3 après la dernière compilation. Des avertissements existants de dépréciation et de dépendances optionnelles des produits de test restent dans les journaux.

Un premier script a essayé de lire le rapport de l’éditeur graphique avant sa fermeture. Son attente a été corrigée et la phase concernée a été réexécutée avec succès. Les autres suites déjà réussies n’ont pas été relancées sans nécessité.

## Documentation et secrets

Le manuel contient 44 pages en deux langues ; les 377 anciennes ancres restent valides, avec les nouvelles sections de cycle de vie. Les 9 vérifications du lecteur passent via file://, avec 21 ressources locales et aucune requête externe. Le contrôle des guides vérifie 127 liens locaux.

Gitleaks n’a trouvé aucun secret dans le snapshot des sources et l’historique Git. Le contrôle final du diff est consigné sous `Reports/SDK074-Gitleaks*`. Les profils, conversations et données Saved ne sont pas inclus dans les snapshots de sources.

## Limites et livraison

UE 5.0/5.1 ne sont pas installés. L’éditeur Unreal Linux, ses dialogues/clipboard et un jeu Android complet n’ont pas été testés pour cette modification ; les restrictions Editor/Runtime sont préservées. Les validations antérieures de l’adaptateur Android ne constituent pas une nouvelle validation de jeu Android 0.7.4.

La version 0.7.4 et ses binaires ont été validés localement. La publication Git est demandée après un nouveau contrôle Gitleaks ; elle ne comprend pas de nouveau tag, de release binaire ni de workflow GitHub. Les plugins existants obtiennent les nouveaux contrôles en appliquant [le prompt de mise à jour](UpdatePlugins074.md) ; les dépôts des produits externes n’ont pas été modifiés automatiquement.
