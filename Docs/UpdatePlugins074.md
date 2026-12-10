# Prompt de mise à jour des plugins déjà intégrés

```text
Mets à jour l’intégration CyUEMCPSDK de ce plugin vers la version native 0.7.4.

Plugin cible : <CHEMIN_PLUGIN>
Préfixe propriétaire existant : <PREFIXE>
SDK de référence : D:\_Project\CyUEMCPSDK

Lis les AGENTS.md, Docs/Implementation074.md, NativeEditorModule.md, UpdateExistingPlugin.md, UnrealPython.md, ReflectionTools.md et SDK080.md du SDK. Examine les différences et crée une sauvegarde vérifiable avant modification.

Préserve les fonctions métier, schémas, identifiants utiles, paramètres, interfaces, profils, conversations, données Saved, licences et plateformes Runtime. Compare les sources embarquées à Embedding.json et migre les adaptations en place. Conserve les identités C++/Python et les bibliothèques natives propres au plugin.

Intègre les contrôles MCP communs du SDK dans les réglages existants du plugin avec CreateMcpSettingsWidget(). S’ils n’ont pas de page appropriée, conserve la section Project Settings fournie automatiquement. Lorsque le produit héberge déjà le widget, utilise SetMcpSettingsPageEnabled(false) pour éviter une seconde section. Réutilise les mêmes contrôles dans tous les plugins ; une seule instance du service propriétaire doit être pilotée.

Fournis la préférence persistante de démarrage automatique, les boutons Start/Stop, l’état réel, l’adresse et les erreurs. Le choix au démarrage s’applique à la prochaine initialisation ; les boutons agissent immédiatement. Initialise le runtime après PostEngineInit même si le listener est désactivé. Ouvrir le chat ne doit pas relancer un MCP arrêté. Actualise le cycle StartupModule/ShutdownModule du bridge et préserve le chat et ses permissions pendant l’arrêt du listener.

Vérifie le nom MCP annoncé avec le nom affiché et l’identifiant du plugin, le projet, la version Unreal et le PID. Déclare les métadonnées minimales : version du plugin, nom/fichier/dossier du projet, version du moteur, racine d’installation et dossier Engine. Vérifie que ue_editor.instance_info et le relais stdio identifient la bonne instance. Aucun jeton, configuration privée, variable d’environnement ou contenu de projet ne doit être ajouté à ces métadonnées.

Raccorde les véritables services métier au registre propriétaire. Conserve leur accès par MCP, IA et unreal.<Prefix>EditorTools.list_tools()/call_tool(). Vérifie un script Python Unreal envoyé via MCP et une chaîne Code Mode. Conserve les descriptions et schémas des outils métier/Unreal, la réflexion disponible, la découverte par catégories, le grep conservé et la documentation à la demande. Maintiens les permissions effectives, les transactions utiles, les annulations et la propriété des ressources. La fin d’une tâche doit préserver les assets intégrés.

Mets à jour les vraies bibliothèques natives, leurs versions/empreintes, les dépendances Editor et les notices ; une modification du seul numéro de version est insuffisante. Préserve Windows/Linux/Android selon les cibles réelles du produit. Ne lie pas l’assistant aux jeux ou serveurs.

Compile et teste localement : démarrage automatique actif/inactif après réinitialisation, Start/Stop, erreur de démarrage, chat avec listener arrêté, identité HTTP/stdio, panneau natif, appels métier Python/MCP/Code Mode, permissions refusées et coexistence de deux intégrations. Passe Gitleaks et documente les plateformes non vérifiées.

Livre Docs/CyUEMCPIntegration.md avec la matrice de couverture, les exemples exécutables adaptés et les preuves de validation. Procède à l’implémentation complète. N’effectue pas de push ni de publication sans instruction couvrant ces actions.
```
