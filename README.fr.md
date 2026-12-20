<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel</a><br>
      <a href="https://github.com/MrMybal/CyUEMCPSDK">GitHub</a><br>
      <a href="https://github.com/MrMybal/CyUEMCPSDK/issues">Problèmes</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <a href="assets/branding/cyuemcpsdk-logo-orange-v2.svg"><img src="assets/branding/cyuemcpsdk-logo-orange-v2.png" alt="CyUEMCPSDK" width="128" height="128"></a><br>
      <sub>Unreal Editor · UE 4.27 · 5.2–5.8</sub><br>
      <a href="#installation">Installation</a> · <a href="#sources">Compiler le SDK</a>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence du SDK</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="Docs/Implementation074.md"><strong>0.7.4</strong></a><br><strong>PUBLIÉE</strong></p>
      <p><a href="https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4"><strong>Télécharger 0.7.4</strong></a><br><sub>Windows x64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyUEMCPSDK</h1>
<p align="center">Par <a href="https://github.com/MrMybal">Cyberalien</a></p>

CyUEMCPSDK permet aux développeurs de plugins Unreal de rendre leurs outils C++ accessibles depuis un chat intégré à l’éditeur et depuis des clients externes via le **Model Context Protocol (MCP)**. Les deux utilisent les mêmes opérations et les mêmes permissions. MCP peut aussi fonctionner seul.

> **Nouveautés de la 0.7.4** · Démarrez ou arrêtez MCP pour chaque plugin dans les paramètres du projet. Vérifiez quel éditeur traite vos requêtes et continuez à utiliser le chat quand le serveur MCP est arrêté. [Notes de version](https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4) · [Limites connues](Docs/Compatibility.md)

[![Le Chat Lab autonome affiche la démonstration Markdown hors ligne avec un extrait de C++ et un tableau](Documentation/DocData/assets/chat-lab-fr.png)](Documentation/DocData/assets/chat-lab-fr.png)

*Le Chat Lab autonome montre le panneau de conversation repris dans Unreal. Dans l’éditeur, un bouton supplémentaire permet de joindre la fenêtre active.*

## Travailler dans l’éditeur

Sélectionnez quelques acteurs dans un niveau et demandez à l’assistant connecté de **lister leurs noms et leurs classes**. Le plugin de référence lit la sélection courante. Si vous lui demandez ensuite de renommer un de ces acteurs, vous pouvez annuler cette modification dans Unreal. La carte reste à enregistrer.

Pour poser une question sur un graphe, activez l’éditeur de Blueprint ou de matériau, revenez au chat et cliquez sur l’icône d’image à côté des réglages. Vérifiez la capture de **toute la fenêtre de l’éditeur** avant de l’envoyer à un modèle qui accepte les images. [Tutoriel de capture](Documentation/Documentation.html#/fr/capture)

- [Blueprints](Docs/BlueprintTools.md) — inspecter un graphe, ajouter une variable et lire les diagnostics du compilateur. [Exemple pas à pas](Documentation/Documentation.html#/fr/blueprint-tutorial)
- [Niveaux et Niagara](Docs/WorldNiagaraTools.md) · [Matériaux](Docs/MaterialTools.md) — modifier des acteurs, des composants, des paramètres Niagara et des valeurs surchargées dans une instance de matériau.
- [Réflexion C++](Docs/ReflectionTools.md) · [Éditeurs spécialisés](Docs/SpecializedEditorTools.md) — consulter les signatures et découvrir les outils associés aux [plugins Unreal actifs](Docs/EditorSupports.md).
- [Code Mode et documentation](Docs/SDK080.md) — enchaîner des appels en JavaScript, rechercher dans les résultats conservés et ouvrir les pages du manuel à la demande.

---

## Installation

### Installer les plugins de référence sous Windows

1. [Téléchargez le ZIP 0.7.4](https://github.com/MrMybal/CyUEMCPSDK/releases/tag/v0.7.4) correspondant à votre version du moteur. Les archives Windows x64 couvrent **UE 4.27 et 5.2 à 5.8**. Vérifiez l’empreinte de votre archive dans [SHA256SUMS.txt](https://github.com/MrMybal/CyUEMCPSDK/releases/download/v0.7.4/SHA256SUMS.txt).
2. Fermez Unreal, sauvegardez les éventuels plugins existants et extrayez **les deux dossiers** `CyUEMCPSDK/` et `CyUEMCP/` dans le dossier `Plugins/` du projet. Conservez les dossiers `Content/`, `Config/` et `Saved/` du projet.
3. Activez **Cy Unreal MCP** (`CyUEMCP`) dans la fenêtre des plugins, puis redémarrez l’éditeur. Le plugin de référence démarre le serveur MCP local. Pour le chat, ouvrez l’assistant depuis votre plugin ou [compilez la démo](#sources).

**Linux x86_64** dispose d’une bibliothèque native qui exige glibc 2.38+ et OpenSSL 3. Les modules Unreal doivent être compilés localement. L’intégration dans l’éditeur Linux, le presse-papiers et les boîtes de dialogue restent à valider. Aucune archive précompilée n’est fournie pour UE 5.0 et 5.1. [Compatibilité](Docs/Compatibility.md)

### Essayer le Chat Lab

Dans la démo compilée depuis les sources, ouvrez **Window → CyUI Assistant Demo**. Sélectionnez **Fournisseurs → Démo / Markdown (sans IA) → Connecter / Nouveau chat** et envoyez `Bonjour`. La démo renvoie une réponse prédéfinie hors ligne, sans compte.

Pour utiliser un modèle, choisissez un fournisseur, configurez son API ou son outil en ligne de commande et sélectionnez le modèle. Dans **Droits et outils de l’app**, activez l’accès aux outils Unreal (**AI may use Unreal tools**), puis ouvrez un nouveau chat. [Configurer un fournisseur](Documentation/Documentation.html#/fr/providers) · [Dépannage](Documentation/Documentation.html#/fr/troubleshooting)

[![Réglages du Chat Lab pour la connexion au fournisseur, le choix du modèle et les droits des outils](Documentation/DocData/assets/providers-fr.png)](Documentation/DocData/assets/providers-fr.png)

### Connecter un client MCP

En **0.7.4**, ouvrez **Project Settings → Plugins → Cy Unreal MCP SDK — MCP** pour vérifier le projet, l’identifiant du processus de l’éditeur (PID) et l’URL locale. Le démarrage et l’arrêt prennent effet immédiatement. Le réglage du démarrage automatique s’applique au prochain lancement du service. Le chat reste disponible quand MCP est arrêté.

Le profil par défaut **Free** permet aux clients locaux qui connaissent l’URL d’exécuter les modifications proposées par le plugin. Dans **Local MCP**, choisissez **Protected** pour exiger un jeton de connexion et une autorisation explicite de modification. Les scripts de confiance utilisent [le Python intégré à Unreal](Docs/UnrealPython.md) et exigent toujours **Unreal mutation permission**. [Les quatre profils d’accès](Documentation/Documentation.html#/fr/permissions)

<details>
<summary><strong>Générer la configuration du client Windows et vérifier l’identité de l’éditeur</strong></summary>

Avec le serveur de référence actif, ouvrez PowerShell à la racine du dépôt. Saisissez le PID du processus Unreal Editor.

```powershell
$EditorPid = Read-Host 'Unreal Editor PID'
$Connection = "$env:LOCALAPPDATA/CyUEMCPSDK/editor-$EditorPid.connection.json"
$env:CYUEMCP_MCP_TOKEN = (Get-Content -Raw -LiteralPath $Connection | ConvertFrom-Json).token
./Scripts/WriteMCPConfig.ps1 -EditorConnection $Connection -Output ./mcp.local.json
```

Utilisez `mcp.local.json` dans votre client. Pour les profils avec jeton, lancez depuis cette session un client qui accepte les variables d’environnement dans les en-têtes HTTP. Gardez les fichiers de connexion et les jetons privés. En **0.7.4**, vérifiez la cible avec ces paramètres de requête MCP `tools/call` en lecture seule.

```json
{"name":"cy_tools_call","arguments":{"name":"ue_editor.instance_info","arguments":{}}}
```

Vérifiez `project_name`, `engine_version` et `pid` avant toute modification. [Ligne de commande et relais stdio](Docs/SDK070.md#cli-et-mcp)

</details>

## Sources

La version **0.7.4** utilise **CyMCPSDK 0.8.0** et **CyUI 1.3.0**. Les deux scripts exigent des copies sans modification locale aux [révisions indiquées dans le manifeste](Plugins/CyUEMCPSDK/Resources/Native/Versions.json). Partez d’un dossier vide avec Git et CMake 3.24 ou plus récents installés.

```sh
git clone https://github.com/MrMybal/CyUEMCPSDK.git
git clone https://github.com/MrMybal/CyMCPSDK.git
git clone https://github.com/MrMybal/CyUI.git
git -C CyMCPSDK checkout --detach ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5
git -C CyUI checkout --detach 03efee03aaae4fc21321db2ef2808c2301107070
cd CyUEMCPSDK
```

<details>
<summary><strong>Compiler et lancer la démo UE 5.3 sous Windows</strong></summary>

Installez les outils C++ de Visual Studio 2022, le SDK Windows et un paquet CMake de libcurl statique x64. Adaptez le chemin de curl et celui du dossier qui contient `UE_5.3/`.

```powershell
./Scripts/BuildNative.ps1 -SDKRoot ../CyMCPSDK -CyUIRoot ../CyUI -CurlRoot D:/Dependencies/curl
./Scripts/Build.ps1 -EngineRoot G:/UnrealEngine -Versions 5.3 -SkipNative
./Builds/UE5.3/Lancer-Demo.cmd
```

Le script natif lance CTest. La compilation Unreal réutilise le même projet de démo. [Créez une archive par version du moteur](Docs/Compatibility.md#build-and-package) avant de compiler la suivante.

</details>

<details>
<summary><strong>Compiler la bibliothèque native Linux x86_64</strong></summary>

Utilisez un compilateur C++20, Ninja, jq, ainsi que des versions statiques de libcurl et SDL3 3.4+ compilées en code indépendant de la position (PIC). Adaptez les chemins aux sources de SDL et aux paquets installés.

```bash
SDL3_SOURCE_DIR=/opt/src/SDL \
  bash Scripts/BuildNativeLinux.sh ../CyMCPSDK ../CyUI \
    -DCURL_ROOT=/opt/curl -DSDL3_DIR=/opt/sdl/lib/cmake/SDL3
```

Le script teste et installe `libCyUEModel.so` dans le plugin de référence. Compilez ensuite la cible Editor de votre projet avec les outils Unreal pour Linux. [Installation Linux](Documentation/Documentation.html#/fr/installation/linux)

</details>

### Intégrer le SDK à votre plugin

Après compilation de la bibliothèque native, choisissez un préfixe unique. Pour une première intégration, indiquez au générateur le dossier qui contient votre fichier `.uplugin`.

```powershell
./Scripts/EmbedEditor.ps1 -PluginPath ../MyProject/Plugins/MyPlugin -Prefix MyPluginAI
```

Le générateur crée un seul module `MyPluginAIEditor` avec ses propres outils, réglages et connexion. Réutilisez les commandes de votre plugin et son accès à l’assistant. L’assistant reste en dehors des versions du jeu. Pour une [intégration existante](Docs/Implementation074.md), conservez les adaptations locales en mettant à jour le module sur place.

[Module Editor](Docs/NativeEditorModule.md) · [Séparation Editor et Runtime](Docs/EditorRuntimeIsolation.md) · [Distribution sur Fab](Docs/Fab.md)

---

## Licence

CyUEMCPSDK est distribué sous [licence MIT](LICENSE). Copyright © 2026 Cyberalien. Lors de l’intégration, conservez la licence de votre plugin, [le copyright et le texte MIT du SDK](Plugins/CyUEMCPSDK/LICENCES/CyUEMCPSDK-MIT.txt) et les [notices des composants utilisés](Plugins/CyUEMCPSDK/LICENCES/) dans la distribution.

### Composants et notices

Cet index renvoie aux textes complets. Conservez tout le dossier `Documentation/` avec la bibliothèque native. [Guide de redistribution](Docs/Licensing.md)

| Bibliothèque · sources | Licence · texte | Utilisation |
| --- | --- | --- |
| [CyMCPSDK 0.8.0](https://github.com/MrMybal/CyMCPSDK/tree/ba03f643fd8173f9aae4e0b1b0e9c313300fe3a5) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyMCPSDK-MIT.txt) | Serveur MCP, fournisseurs et Chat Lab. |
| [CyUI 1.3.0](https://github.com/MrMybal/CyUI/tree/03efee03aaae4fc21321db2ef2808c2301107070) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyUI-MIT.txt) | Interface native dans l’éditeur. |
| [nlohmann/json](https://github.com/nlohmann/json) · [cpp-httplib](https://github.com/yhirose/cpp-httplib) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT (JSON)](Plugins/CyUEMCPSDK/LICENCES/nlohmann-json-MIT.txt) · [MIT (HTTP)](Plugins/CyUEMCPSDK/LICENCES/cpp-httplib-MIT.txt) · [MIT (SHA-256)](Plugins/CyUEMCPSDK/LICENCES/PicoSHA2-MIT.txt) | Messages JSON, HTTP local et hachage. |
| [libcurl](https://curl.se/libcurl/) | [curl](Plugins/CyUEMCPSDK/LICENCES/curl-COPYING.txt) | Client HTTP statique. Windows utilise Schannel et Linux utilise OpenSSL 3 du système. |
| [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) · [miniz](https://github.com/richgel999/miniz) | [MIT (ImGui)](Plugins/CyUEMCPSDK/LICENCES/DearImGui-MIT.txt) · [MIT (MD4C)](Plugins/CyUEMCPSDK/LICENCES/MD4C-MIT.txt) · [MIT (miniz)](Plugins/CyUEMCPSDK/LICENCES/Miniz.txt) | Contrôles, Markdown et documents compressés. |
| [Lexilla, Scintilla, SciTE](https://www.scintilla.org/) | [Lexilla](Plugins/CyUEMCPSDK/LICENCES/Lexilla.txt) · [Scintilla](Plugins/CyUEMCPSDK/LICENCES/Scintilla.txt) · [SciTE](Plugins/CyUEMCPSDK/LICENCES/SciTE-Properties.txt) | Coloration du code et définitions de langages. |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | [SIL OFL 1.1](Plugins/CyUEMCPSDK/LICENCES/JetBrainsMono-OFL.txt) | Police intégrée pour le code. |
| [ProggyClean](https://github.com/bluescan/proggyfonts) · [ProggyForever](https://github.com/ocornut/proggyforever) | [MIT (ProggyClean)](Plugins/CyUEMCPSDK/LICENCES/ProggyClean-MIT.txt) · [MIT (ProggyForever)](Plugins/CyUEMCPSDK/LICENCES/ProggyForever-MIT.txt) | Polices intégrées à Dear ImGui. |
| [QuickJS-NG 0.18.0](https://github.com/quickjs-ng/quickjs) | [MIT](Plugins/CyUEMCPSDK/LICENCES/QuickJS-NG-MIT.txt) | Moteur JavaScript facultatif de Code Mode. |
| [CyInsightLib 0.1.1](https://github.com/MrMybal/CyInsightLib) | [MIT](Plugins/CyUEMCPSDK/LICENCES/CyInsightLib-MIT.txt) | Bibliothèque partagée des versions avec traçage. |
| [SDL 3.4.2](https://github.com/libsdl-org/SDL/tree/release-3.4.2) · [ImGui SDL3](https://github.com/ocornut/imgui/tree/master/backends) | [zlib](Plugins/CyUEMCPSDK/LICENCES/SDL3-zlib.txt) · [MIT](Plugins/CyUEMCPSDK/LICENCES/ImGuiSDL3-MIT.txt) | Fenêtres, presse-papiers et dialogues sous Linux. |
| [stb](https://github.com/nothings/stb) | [MIT ou domaine public](Plugins/CyUEMCPSDK/LICENCES/stb.txt) | Lecture d’images et écriture PNG sous Linux. |
| [libstdc++ / libgcc](https://gcc.gnu.org/) | [GPL avec exception des bibliothèques d’exécution GCC](Plugins/CyUEMCPSDK/LICENCES/GCC-Runtime.txt) | Liaison statique sous Linux. Voir les conditions propres à chaque composant. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/9837f815cdaa67e3206f68e15d04f4700f040dbf) | [MIT](Documentation/DocData/CyDoc-MIT.txt) | Lecteur du manuel hors ligne. |
| [marked](https://github.com/markedjs/marked) · [PrismJS](https://github.com/PrismJS/prism) · [esbuild](https://github.com/evanw/esbuild) | [MIT (marked)](Documentation/DocData/notices/marked-MIT.txt) · [MIT (PrismJS)](Documentation/DocData/notices/PrismJS-MIT.txt) · [MIT (esbuild)](Documentation/DocData/notices/esbuild-MIT.txt) | Génération du manuel uniquement. |

## Références

- Ouvrez le [manuel français](Documentation/Documentation.html#/fr/overview) depuis le dossier `Documentation/` téléchargé ou utilisez **F1 → Open full manual** dans le Chat Lab. GitHub affiche le code HTML.
- [Première conversation](Documentation/Documentation.html#/fr/quickstart) · [Chat Lab](Docs/SDKWorkspace.md) · [Architecture](Docs/Architecture.md) · [Intégration à un projet](Docs/ProjectIntegration.md)
- [Dépôt](https://github.com/MrMybal/CyUEMCPSDK) · [Versions publiées](https://github.com/MrMybal/CyUEMCPSDK/releases) · [Suivi des problèmes](https://github.com/MrMybal/CyUEMCPSDK/issues)

<details>
<summary><strong>AI Usage</strong></summary>

- [Consignes du projet](AGENTS.md)
- [Compiler les plugins de référence](Docs/Compatibility.md#build-and-package)
- [Intégrer le SDK à un plugin](Docs/Implementation074.md) · [Mettre à jour une intégration existante](Docs/UpdatePlugins074.md)
- [Outils et schémas Unreal](Docs/SDK080.md#discovery-and-categories) · [API Python intégrée](Docs/UnrealPython.md)

</details>
