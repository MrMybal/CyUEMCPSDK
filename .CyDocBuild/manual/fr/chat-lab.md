---
id: chat-lab
title: Chat Lab dans Unreal
description: Se connecter, envoyer des messages, joindre les outils et ouvrir un accès MCP externe.
section: Chat et connexions
parent: overview
order: 2
sourceRevision: 20
previous: capture
next: providers
---

## Se connecter {#connect}

La roue dentée ouvre **Providers**, **Local MCP**, **Logs** et **Help**. **Close** revient au chat et au brouillon ; **F1** ouvre Help. Chaque vue hôte possède sa conversation/session et son espace de capture. Un profil fournisseur décrit des réglages, pas un onglet de chat indépendant.

Choisissez une carte puis **Connect / New chat**, ou double-cliquez dessus. **Automatic connection** détecte les CLI natives, les installations npm prises en charge, les services locaux actifs et les variables d’environnement d’API. La connexion est préparée sans envoi. **Detect again** relance la détection, sans installation ni authentification. Les API distantes présentent leur catalogue réel et attendent votre choix. [Configurer un fournisseur](doc:providers#configure)

```image
{"id":"provider-settings","src":"assets/providers-fr.png","alt":"Catalogue et champs de connexion du SDK autonome réutilisés dans l’intégration Unreal","controls":"minimal"}
```

```image
{"id":"automatic-connection","src":"assets/chat-auto-fr.png","alt":"Ancienne capture du SDK autonome illustrant la détection automatique ; elle ne prouve pas l’accès à la génération pour votre compte","controls":"minimal"}
```

Ces images conservées expliquent les commandes communes. Unreal possède la fenêtre et ajoute la capture. Installation, authentification et accès aux modèles dépendent du fournisseur et du compte choisis.

## Envoyer et arrêter {#messages}

**Entrée** ou **Ctrl+Entrée** envoie ; **Maj+Entrée** insère une ligne. **Attach files** sélectionne des fichiers ; **Ctrl+V** peut coller une image ou des fichiers copiés. Vérifiez noms et miniatures avant l’envoi. L’icône d’image avant Settings prépare une [capture Unreal](doc:capture). Les pièces jointes partent uniquement lors de l’envoi explicite du message.

Le texte arrive en Markdown. **Follow responses** règle le défilement. **Ctrl+F** recherche dans le chat ; **↑** dans une saisie vide rappelle votre dernier message. Survolez un message ou faites un clic droit pour **Copy message** ou **Reply**. Reply prépare une citation dans le brouillon. Son aperçu se trouve dans **…**. Modifier ou confirmer la suppression d’un tour d’historique géré par le SDK laisse la génération inactive. L’historique natif reste géré par le fournisseur.

Les images s’agrandissent dans le lecteur SDK. Les fichiers textuels proposent un aperçu ; **Save attachment** écrit leurs octets incorporés à l’emplacement choisi. Un format sans décodeur conserve sa carte et l’enregistrement. L’aperçu ne charge pas d’images Markdown distantes arbitraires. Les formats acceptés par le décodeur, le transport et le modèle sont distincts.

**Stop** conserve le texte reçu. Une réponse échouée garde l’explication d’origine et les codes du fournisseur. **Reconnect** reprend explicitement sans renvoyer la demande. [Historique](doc:conversations)

## Lire le journal {#logs}

Dans **Settings → Logs**, filtrez le texte ou **Errors only**, réglez **Follow log**, utilisez **Copy log** ou **Open log file**. L’infobulle du nom indique le chemin réel : le stockage dépend de l’intégration propriétaire. **Clear view** conserve le fichier. Les lignes distinguent détection, protocole, compte, modèle, connexion et génération ; les secrets sont masqués. La vue garde 2 000 lignes et chaque fichier est limité à 8 Mio. Un avertissement de journalisation n’annule pas la génération.

```image
{"id":"connection-journal","src":"assets/logs-fr.png","alt":"Journal du SDK autonome avec un refus reproduit par simulateur ; Unreal réutilise ces commandes de diagnostic","controls":"minimal"}
```

## Autoriser les outils Unreal pour l’IA {#commands}

Dans **Providers → Permissions and app tools**, activez **AI may use Unreal tools**, puis créez un chat pour joindre le catalogue actuel. La liaison directe prend en charge Codex et les transports API compatibles ; les autres CLI natives demandent leur configuration MCP propre. Les opérations Unreal enregistrées remplacent les commandes de compteur de l’exemple autonome.

**Free** et **Token only** autorisent les modifications enregistrées. **Local controlled** et **Protected** exigent **Unreal mutation permission** pour modifier. Le Python embarqué de confiance exige toujours cette autorisation. Les permissions de fichiers du fournisseur sont distinctes. [Tableau des permissions](doc:permissions#policy)

## Connecter une autre application {#external}

Activez **Local MCP** et copiez son adresse. Le service écoute sur `127.0.0.1`. Arrêtez-le avant de changer l’exigence de jeton, puis redémarrez-le. Choisissez le descripteur du PID d’éditeur et du plugin voulus. Le chemin Windows de référence est `%LOCALAPPDATA%/CyUEMCPSDK/editor-<pid>.connection.json`.

```powershell
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Définissez `$Connection` avec le véritable descripteur. Free demande seulement l’URL. Token only/Protected utilisent `CYUEMCP_MCP_TOKEN` pour les clients acceptant `${VAR}` dans les en-têtes HTTP. Une intégration générée utilise sa variable de module. [Configurer un client](doc:unreal-integration#external)

Le même port expose `/mcp` et `/v1` pour le JSON direct du SDK. Cette lecture décrit les opérations enregistrées :

```json
{"method":"describe"}
```

Le service annonce son nom, sa version et l’exigence de jeton dans `/.well-known/cymcp`, sans publier de secret ni d’outils. Arrêter MCP ferme l’accès externe. Chat et clients externes partagent les permissions du registre. [Référence SDK des opérations](doc:operations)
