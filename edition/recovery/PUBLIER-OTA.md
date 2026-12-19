# Publier une mise à jour OTA de la Muse Radio

**Exemple de passage de B24 à B25 · Muse Radio S3 · partitionnement B · 8 Mio**

> **La version publiée est la B30.** L’exemple B25 ci-dessous est historique. Vérifier les numéros disponibles et choisir B31 ou plus. Voir le [compte rendu des tests B25](B25-TESTS.md).

La radio consulte la release GitHub marquée **Latest**. Une fois la mise à jour proposée, l’utilisateur décide de l’installer sur la radio. Le webloader USB et la mise à jour Wi-Fi ont des circuits de publication distincts.

| Pour B25 | Valeur exacte |
|---|---|
| Dépôt | [RASPIAUDIO/MuseRadio-DEMO](https://github.com/RASPIAUDIO/MuseRadio-DEMO) |
| Numéro à compiler et à signer | `25` |
| Tag GitHub | `muse-b-25` |
| Titre conseillé | Muse Radio Squeezelite Edition — B25 |
| Fiche signée | `muse-b.v1` · 121 octets |
| Lecteur signé via la fiche | `muse-radio-b.bin` · 5 Mio maximum |
| Version attendue après installation | `2.0-squeezelite-b25` |

**Pour la version suivante**, incrémenter le dernier numéro diffusé. Les noms des deux fichiers restent fixes. Ne jamais réutiliser un numéro déjà diffusé, même pour corriger une erreur.

## 1. Vérifier le point de départ

- Sur la radio pilote, ouvrir `http://<IP-de-la-Muse>/api/system`. Vérifier `layout = B` et une version B24 ou ultérieure équipée du Recovery OTA signé. La B23 de laboratoire exige d’abord une intervention USB sur le lecteur et le Recovery. Les versions antérieures exigent aussi une migration du partitionnement.
- Contrôler les [releases existantes](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases) et les numéros déjà déployés. Une B24 ne proposera jamais une autre B24.
- **Avant la première publication**, intégrer au commit les sources du lecteur et tout le dossier `edition/recovery` nécessaire à la reconstruction, y compris la clé publique `ota/MuseTrust.h`. Relire le diff et vérifier que le commit contient les fichiers attendus. Ne pas inclure la clé privée, les sauvegardes de flash, le dossier `.pio` ou les données privées du banc.
- Utiliser le poste de compilation configuré et le compte Windows qui détient la clé de signature. La clé privée est protégée par DPAPI. Ne jamais relancer `--init` pour une mise à jour. Prévoir une sauvegarde sécurisée et récupérable de la clé avant diffusion à grande échelle. Les appareils installés font confiance à la clé publique existante.

## 2. Compiler et signer en local

Exécuter les blocs dans **la même fenêtre PowerShell**, depuis la racine du dépôt. Le chemin du banc actuel est `F:\MuseRadio-beta21\publication`. Les dossiers de compilation et de sortie doivent être neufs. En cas de nouvel essai, choisir d’autres chemins.

```powershell
$ErrorActionPreference = 'Stop'
Import-Module Microsoft.PowerShell.Utility
$n = 31  # Exemple après B30. Vérifier la disponibilité du numéro.
$tag = "muse-b-$n"
$repo = 'RASPIAUDIO/MuseRadio-DEMO'
$work = "F:\mb$n"
$build = "$work\build-b\muse_radio_squeezelite"
$out = "F:\mr-recovery\release$n"
$key = "$env:LOCALAPPDATA\MuseRadioOTA\muse-b.dpapi"

if (!(Test-Path -LiteralPath $key -PathType Leaf)) { throw 'Clé de signature absente' }
if ((Test-Path -LiteralPath $work) -or (Test-Path -LiteralPath $out)) {
    throw 'Choisir deux dossiers neufs'
}
git ls-files --error-unmatch edition/recovery/prepare.py edition/recovery/ota/MuseTrust.h
if ($LASTEXITCODE) { throw 'Sources OTA absentes de Git' }
$changes = git status --porcelain
if ($LASTEXITCODE -or $changes) { throw 'Vérifier et enregistrer les changements avant le build' }
$commit = git rev-parse HEAD
if ($LASTEXITCODE) { throw 'Commit introuvable' }
git remote get-url origin
if ($LASTEXITCODE) { throw 'Dépôt distant absent' }
Write-Host "Vérifier le dépôt $repo et le commit $commit"
```

Vérifier que `origin` désigne le dépôt indiqué dans le tableau. [Préparation du poste](../../AGENTS.md) avec Git, Python, PlatformIO, ESP-IDF, protoc et protobuf. La signature Windows utilise aussi `cryptography` et `pywin32`.

```powershell
python -X utf8 edition/recovery/prepare.py $work $n
if ($LASTEXITCODE) { throw 'Échec de compilation' }
python -X utf8 edition/recovery/release.py --key $key --build $build --number $n --out $out
if ($LASTEXITCODE) { throw 'Échec de signature' }
if ((Get-Item "$out\muse-b.v1").Length -ne 121) { throw 'Fiche invalide' }
if ((Get-FileHash "$build\firmware.bin").Hash -ne (Get-FileHash "$out\muse-radio-b.bin").Hash) {
    throw 'Binaire différent du build'
}
Get-ChildItem -LiteralPath $out -File | Get-FileHash -Algorithm SHA256
```

[prepare.py](prepare.py) construit une copie de travail pour le plan B. [release.py](release.py) contrôle la cible, la version, les partitions et la clé, puis signe la fiche qui contient l’empreinte du lecteur. **Ces commandes ne publient rien.** Une mise à jour ordinaire ne remplace ni le Recovery ni le chargeur ni les partitions.

## 3. Valider le candidat

Tester **les deux fichiers exacts** du dossier de sortie sur le [banc isolé](OTA.md#emulator). Sur le banc Linux, définir les [variables du test](README.md#reproducing-the-lab), notamment `BUILD` pour le dossier du lecteur candidat, `RELEASE` pour le dossier des deux fichiers signés et `FIXTURE` pour le lecteur de départ simulé. Exécuter [run.sh](lab/run.sh) depuis un répertoire temporaire vide avec les données synthétiques. Garder les empreintes avec le numéro de commit et les résultats de test.

Le [scénario OTA](lab/github_lab.py) lit le numéro dans la fiche et vérifie la version proposée et installée. Pour les tests de migration filaire, définir `BASELINE` avec le répertoire du lecteur initial correspondant au Recovery compilé (B24 sur ce banc). Ne pas modifier le Recovery de production pour chaque candidat.

Pour rejouer uniquement l’OTA, depuis un répertoire vide sous Linux, avec les chemins absolus du banc et `REC` pointant sur `edition/recovery`, utiliser la commande suivante.

```bash
unshare -Urn python3 -u "$REC/lab/sim.py" "$WEB" "$BUILD" "$SEED" "$EMU" github "$FIXTURE" "$RELEASE"
```

- [ ] La version apparaît. Un refus ou 12 secondes d’attente ne téléchargent aucun firmware.
- [ ] Une fiche falsifiée et un fichier altéré sont rejetés.
- [ ] Après confirmation, l’installation se termine, y compris après reprise d’une écriture interrompue.
- [ ] Le nouveau lecteur retrouve les stations, le Wi-Fi et le mode muet. La réactivation rétablit le volume précédent.

## 4. Créer le tag et le brouillon GitHub

**À partir d’ici, les opérations quittent le PC.** Le premier envoi du tag rend son code accessible dans ce dépôt public, même si la release est encore en brouillon. Une fois le code approuvé, créer le tag sur le commit qui a fourni le binaire.

```powershell
git tag -a $tag $commit -m "Muse Radio Squeezelite Edition B$n"
if ($LASTEXITCODE) { throw 'Tag déjà utilisé ou création impossible' }
git push origin "refs/tags/$tag"
if ($LASTEXITCODE) { throw 'Envoi du tag impossible' }
```

1. Ouvrir [Nouvelle release](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/new) et sélectionner le tag existant indiqué par `$tag` (**muse-b-25** dans le cas historique, **muse-b-26** pour B26). Vérifier le numéro et le commit.
2. Saisir le titre et les changements visibles par l’utilisateur. Préciser la compatibilité avec les Muse Radio S3 déjà équipées du Recovery OTA B24 ou ultérieur.
3. Déposer directement **muse-b.v1** et **muse-radio-b.bin** depuis `$out`. Garder ces noms exacts. Le ZIP du code généré par GitHub est indépendant.
4. Cliquer sur **Save draft**. Rouvrir le brouillon et vérifier les deux pièces jointes. Le brouillon ne déclenche aucune notification sur les radios.

## 5. Rendre la version visible

Dans le brouillon, laisser **This is a pre-release** décoché, cocher **Set as latest release**, puis cliquer sur **Publish release**. Ce canal est commun à toutes les Muse compatibles. Il n’existe pas de diffusion limitée à une seule radio via Latest.

**Attention aux autres releases du dépôt.** Si une autre release devient Latest sans la fiche `muse-b.v1`, la détection OTA s’arrête. Garder les essais en brouillon ou en préversion. Le webloader public reste une opération séparée. Ne jamais y déposer le lecteur B à l’ancien emplacement `0x400000`.

## 6. Vérifier exactement ce que télécharge la radio

La fiche provient de **Latest**, puis la radio construit le lien du binaire à partir du numéro signé. Vérifier les deux chemins publics sans authentification.

```powershell
$base = "https://github.com/$repo/releases"
$urls = @{
    'muse-b.v1' = "$base/latest/download/muse-b.v1"
    'muse-radio-b.bin' = "$base/download/$tag/muse-radio-b.bin"
}
foreach ($name in $urls.Keys) {
    $tmp = [System.IO.Path]::GetTempFileName()
    try {
        curl.exe --fail --silent --show-error --location --max-time 120 --output $tmp $urls[$name]
        if ($LASTEXITCODE) { throw "Téléchargement impossible pour $name" }
        if ((Get-FileHash $tmp).Hash -ne (Get-FileHash "$out\$name").Hash) {
            throw "Empreinte publique différente pour $name"
        }
        Write-Host "OK $name"
    } finally {
        Remove-Item -LiteralPath $tmp
    }
}
```

Pour reproduire le test historique B24 vers B25, utiliser une Muse encore en B24. Pour B26, partir de B25 et adapter les valeurs attendues ci-dessous. Envoyer `ota check` dans la console série ou redémarrer et attendre environ 30 secondes avec le Wi-Fi connecté. Le contrôle automatique se répète toutes les 24 heures. Sur l’écran de lecture, maintenir la molette des stations pendant **1,5 s**, relâcher puis appuyer brièvement dessus pour installer. La molette de volume permet de reporter. Garder la radio alimentée.

| Dans `/api/system` | Interprétation |
|---|---|
| `available`, `update_version = 25` | Offre reçue sur B24, en attente de confirmation |
| `firmware = 2.0-squeezelite-b25`, `layout = B` | Installation réussie. Après le prochain contrôle, attendre `current` si B25 est toujours Latest |
| `no_release`, `update_http = 404` | Vérifier Latest et le nom de la fiche signée |
| `invalid` | Contrôler la fiche, le format et la clé. Suspendre la diffusion en cas de doute |
| `offline` | Vérifier Wi-Fi, accès GitHub et code HTTP. Le lecteur réessaie après environ une heure |

## Si une erreur est découverte après publication

Retirer l’offre aux nouvelles radios en remettant la précédente release compatible en Latest, si elle existe. Si c’est la première, retirer la release défectueuse du canal stable et vérifier l’URL publique. Une radio ayant déjà lu la fiche peut encore avoir l’offre en mémoire. Les appareils déjà mis à jour n’installent pas un numéro inférieur.

Pour revenir à du code connu, reprendre le dernier code sain et publier sous un numéro supérieur avec une nouvelle signature. Conserver les anciens fichiers intacts pour les appareils en reprise. Si le nouveau lecteur ne démarre plus, suivre la [procédure de secours](README.md#one-time-migration-and-fallback). Il n’y a pas de retour automatique vers un second lecteur.

Références GitHub · [Gestion des releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) · [Liens vers Latest](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases)
