# Muse Radio · Réveil vocal et commandes

[English](VOICE.md) · [Installer la B30](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) · [Exemple FIP à copier](fip-assist.yaml) · [Retour au guide](../../README.md)

## B30 · Choisir un mot de réveil

Avec un micro branché sur la Muse, vous pouvez démarrer une station sans toucher la radio. **Un seul mot de réveil est actif à la fois.** La détection se fait sur la Muse. Pour un premier essai, lancez la station de la touche 3. Vous n’avez besoin ni de Home Assistant ni d’une clé pour cet essai.

| Pour accéder aux réglages | Marche à suivre |
|---|---|
| Wi-Fi | Sur le même réseau, ouvrez `http://<IP-de-la-Muse>/system` avec l’adresse de votre radio. |
| USB | Allumez la Muse normalement, hors mode BOOT. Dans Chrome, ouvrez le [configurateur](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3), cliquez sur **Open settings over USB**, sélectionnez la Muse puis **System**. |

1. Allez dans **System → Services → Hands-free voice**. Dans **Wake word**, choisissez **Okay Nabu**, **Hey Mycroft** ou **Hey Jarvis**.
2. Dans **When heard**, choisissez **Play preset 3**. Vérifiez que la touche 3 correspond à une station configurée. Laissez **Say “Stop”** sur **Off** pour écouter uniquement le mot choisi.
3. Cliquez sur **Save voice settings**. Revenez à l’écran de lecture et fermez les menus de la Muse. Maintenez **la molette du haut (VOL) pendant 3 secondes**, puis relâchez. Le message **Local wake mic ON** confirme l’activation.
4. Si vous avez choisi **Hey Jarvis**, dites simplement « Hey Jarvis ». La Muse lance la station de la touche 3. Inutile d’ajouter une commande.

**Pour changer d’action**, modifiez **When heard**, enregistrez et réactivez l’écoute avec VOL.

| Action | Résultat |
|---|---|
| **Play preset 1, 2 ou 3** | Lance la station affectée à la touche choisie. |
| **Pause or silence playback** | Interrompt la radio jusqu’à la réactivation du son. Demande une pause à LMS ou à un groupe Sendspin compatible. Pour les autres sources, coupe le son sur la Muse. |
| **Ask Home Assistant** | Après [appairage](#1-connecter-le-micro-à-assist), dites le mot choisi, attendez **MIC ON**, posez votre question puis marquez une pause. **CHECK** annule la demande. |

**Pour arrêter l’écoute**, maintenez à nouveau VOL 3 secondes. Redémarrer ou enregistrer les réglages vocaux désactive aussi l’écoute. Pour retirer le mot de réveil, sélectionnez **Wake word → Off** et enregistrez. L’appui maintenu sur la molette du bas reste disponible pour Assist.

La détection n’envoie pas le son ambiant sur le réseau. Avec Assist, seule la demande qui suit le réveil est transmise à Home Assistant. Le micro USB et le partage Sendspin Duplex sont indépendants. Arrêtez le partage et revenez à l’écran de lecture avant d’activer l’écoute. Si la musique couvre votre voix, baissez le volume ou utilisez la molette du bas. La commande facultative **Stop** peut réagir à la musique ou à la télévision. [Essais et limites](B30.md)

## Demander FIP à Home Assistant avec la molette

Sur l’écran de lecture, maintenez **la molette du bas**. Quand le bandeau rouge **MIC ON** apparaît, dites « Mets ma radio préférée » en gardant la molette enfoncée. Relâchez-la pour envoyer la phrase. Une fois la règle ci-dessous installée, la Muse annonce FIP et passe sur **Sendspin**.

![Façade de la Muse, molette des stations éclairée en vert et touche de validation pour annuler](../docs/guide/voice-dial-fr.svg)

Le délai de 0,4 seconde permet de garder le clic court pour la sélection. Appuyez sur **✓** pendant le maintien pour annuler. Au bout de 15 secondes, la Muse abandonne la phrase. La molette du haut conserve le volume, le mode muet et les informations audio.

## Ce qu’il faut

- Une **Muse Radio ESP32-S3** avec la B30, un micro compatible branché sur la Muse, du Wi-Fi et un câble USB de données pour le premier appairage. L’ordinateur peut ensuite être débranché si la radio reste alimentée.
- **Home Assistant** avec Assist configuré pour le français, une reconnaissance vocale et une synthèse vocale. Pour reproduire cet exemple, choisissez l’agent de conversation intégré de Home Assistant.
- **Music Assistant Server**, son [intégration dans Home Assistant](https://www.home-assistant.io/integrations/music_assistant/), le lecteur Sendspin et le fournisseur Radio Browser pour FIP. Les appareils doivent pouvoir communiquer sur le même réseau. LMS est facultatif.

![La Muse envoie la voix à Assist par ESPHome. Home Assistant demande FIP à Music Assistant qui la diffuse par Sendspin.](../docs/guide/voice-path-fr.svg)

Pour demander l’heure, seule la première connexion est nécessaire. Pour écouter FIP, configurez aussi la seconde. **Laissez le partage Sendspin Duplex désactivé** pendant une commande vocale.

## 1. Connecter le micro à Assist

![Dans System puis Services, Enable / show key donne la clé ESPHome et Show pairing token le jeton Sendspin](../docs/guide/voice-keys-fr.svg)

1. Allumez la Muse normalement, hors mode BOOT. Dans Chrome sur ordinateur, ouvrez le [configurateur USB](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3). Cliquez sur **Open settings over USB**, sélectionnez la Muse puis ouvrez **System → Services**.
2. Sous **Home Assistant**, cliquez sur **Enable / show key**. Copiez la clé privée dans la minute. Elle reste accessible par USB. Ne la publiez jamais. Notez l’adresse IP de la radio puis cliquez sur **Restart radio**.
3. Dans Home Assistant, ouvrez **Paramètres → Appareils et services → Ajouter une intégration → ESPHome**. Sélectionnez la Muse détectée ou saisissez son IP, port **6053**, puis collez la clé de chiffrement. Conservez le firmware Squeezelite installé.
4. Sur la fiche ESPHome de la Muse, vérifiez l’assistant associé au satellite vocal. Choisissez le profil français. Après reconnexion, le statut **Home Assistant** de la Muse doit indiquer **Connected**.
5. Sur l’écran de lecture, maintenez la molette du bas, attendez **MIC ON**, demandez « Quelle heure est-il ? » puis relâchez. La musique se coupe sur la Muse le temps de l’échange, puis reprend à la position courante si la source ne change pas. Vérifiez le volume et le mode muet si vous voyez la réponse sans l’entendre.

## 2. Vérifier la musique avant la commande vocale

1. Dans **System → Services**, cochez **Enable Sendspin**, nommez le lecteur et cliquez sur **Save Sendspin settings**. Redémarrez si vous avez changé ces réglages.
2. Dans Music Assistant, activez le [fournisseur Sendspin](https://www.music-assistant.io/player-support/sendspin/) et sélectionnez la Muse. Si Music Assistant demande un **Pairing token**, utilisez **Show pairing token** dans les réglages Sendspin de la radio. Si le lecteur est déjà associé, conservez cet appairage.
3. Dans Music Assistant, recherchez **FIP** dans Radio Browser, ajoutez la station principale à la bibliothèque et lancez-la sur la Muse. Vérifiez que l’écran indique **Sendspin**. Arrêtez la lecture de test.
4. Dans Home Assistant, ouvrez **Paramètres → Appareils et services → Entités**. Filtrez sur **Music Assistant** et copiez l’identifiant du lecteur de la Muse. Il peut différer de `media_player.muse_radio_sendspin`. Évitez de sélectionner le lecteur LMS ou le satellite vocal.

## 3. Associer une phrase à FIP

1. Ouvrez [l’exemple YAML](fip-assist.yaml) et copiez son contenu. Dans Home Assistant, ouvrez **Paramètres → Automatisations et scènes**, créez une automatisation vide, puis sélectionnez **⋮ → Modifier en YAML**.
2. Collez le contenu et remplacez `entity_id` par l’identifiant copié à l’étape précédente. Enregistrez et activez l’automatisation. **Cette règle remplace la file de lecture du lecteur choisi.** Elle s’exécute dans Home Assistant et ne nécessite aucune permission supplémentaire pour que la Muse lance des actions.
3. Essayez d’abord « Mets ma radio préférée » dans la fenêtre texte d’Assist, puis à la molette. Une fois la phrase reconnue, la règle pointe directement vers la fiche FIP. Cela évite les erreurs de recherche sur un nom court.
4. Pour une autre station, dupliquez la règle et changez la phrase, l’URI de la station dans `media_id` et la réponse. La phrase peut aussi déclencher une scène ou une lumière en changeant l’action dans Home Assistant.

**Essai réalisé** · Le profil anglais a reconnu « I want to listen to my favourite French radio station » et lancé FIP. Les formulations françaises sont proposées pour un profil français. L’installation du firmware ne crée aucune automatisation chez vous.

## Si rien ne se passe

| Symptôme | Vérification |
| --- | --- |
| Aucun bandeau rouge | Revenez à l’écran de lecture. Fermez le navigateur LMS, les réglages, les infos ou la proposition de mise à jour. Quittez le partage avec ✓ et vérifiez **Connected**. |
| Le texte fonctionne, la voix échoue | Vérifiez le branchement des micros et la langue du satellite. Dans les paramètres des assistants vocaux, ouvrez le débogage de l’assistant et lisez la transcription. |
| L’heure fonctionne, mais FIP ne démarre pas | Vérifiez la trace de l’automatisation, le lecteur ciblé et Radio Browser. Essayez son action depuis Home Assistant. |
| Le mauvais appareil joue | Vérifiez l’entité Music Assistant et les groupes. La règle envoie toujours la musique au lecteur indiqué. |

### Confidentialité

La Muse garde la phrase en mémoire vive jusqu’au relâchement. L’annulation avant le relâchement l’efface. Après envoi, le traitement et la conservation dépendent de votre configuration Assist, locale ou dans le cloud. Le micro USB du PC reste indépendant. Le [partage en direct](DUPLEX.md) utilise **✓ pendant 2 secondes** puis **1** pour l’audio du PC ou **2** pour le micro. Il nécessite un serveur compatible. Le mode muet des haut-parleurs ne coupe pas ce partage. Appuyez sur **✓** pour l’arrêter.

[Réglages techniques et essais](HOME_ASSISTANT.md) · [Intégration ESPHome](https://www.home-assistant.io/integrations/esphome/) · [Phrases personnalisées Assist](https://www.home-assistant.io/voice_control/custom_sentences/)
