# Änderungen

## 0.9.0 – 2026-12-26

- Neue Einstellung **Mehrere Synchronisationen gleichzeitig ausführen** mit
  **Höchstens gleichzeitig** (Vorgabe: aus): Mehrere Synchronisationen laufen
  nebeneinander, damit eine große Sicherung die übrigen nicht aufhält.
  „Automatisch“ richtet die Anzahl nach dem Rechner. Synchronisationen, die
  denselben Ordner berühren, laufen weiterhin nacheinander; je Server oder
  Cloud-Konto laufen höchstens zwei zugleich, je Handy eine. Gilt auch für den
  Hintergrunddienst.
- Im fortlaufenden Betrieb und im Hintergrunddienst hält eine lange
  Synchronisation die übrigen nicht mehr auf: Was fällig ist und nicht
  denselben Ordner berührt, startet, während sie noch läuft.
- Große Dateien (ab 64 MiB) werden bei gleichzeitigen Synchronisationen in
  Abschnitten übertragen, wenn ein zweiter Strom messbar schneller ist: über
  SFTP in beide Richtungen und von Server zu Server, beim Download von
  WebDAV, Google Drive, OneDrive, Dropbox und S3 sowie beim Upload zu S3.
- Behoben: Ein abgebrochener oder fehlgeschlagener Upload löschte in einigen
  Fällen die alte, unversehrte Datei im Ziel: auf Handys, bei S3, Google
  Drive, OneDrive und Dropbox sowie auf SFTP-Servern, wenn die Zieldatei gar
  nicht zum Schreiben geöffnet werden konnte.
- Der **Fortschritt** zeigt bei gleichzeitigen Synchronisationen je laufender
  Synchronisation eine Zeile mit ihrem Namen und der Datei; der Balken läuft
  weiter über alle Dateien.
- Die **Übertragungsgrenze** gilt für alle gleichzeitigen Übertragungen
  zusammen, über SSH, zu Cloud-Speichern und zu verbundenen Rechnern.
- Treffen gleichzeitige Synchronisationen auf unbekannte **Host-Schlüssel**,
  erscheint eine Rückfrage nach der anderen; für denselben Server wird nur
  einmal gefragt.
- Im **Protokoll** steht bei gleichzeitigen Synchronisationen vor jeder Zeile
  in eckigen Klammern, zu welcher Synchronisation sie gehört.
- Behoben: Ein Durchlauf galt als erfolgreich, wenn der Server währenddessen
  nicht mehr erreichbar war oder das Laufwerk von Quelle oder Ziel abgezogen
  wurde. Beides wird jetzt gemeldet und beendet den Durchlauf dieser
  Synchronisation.
- Behoben: Eine beidseitige Synchronisation einer einzelnen Datei löschte die
  lokale Datei, wenn die Adresse bei OneDrive oder WebDAV ins Leere führte.
  Fehlt der Ordner der Datei, wird nichts gelöscht und der Durchlauf meldet es.
- macOS: AutoFileSync setzt macOS 26 voraus.

## 0.8.0 – 2026-12-21

- Die **Baumansicht** ordnet die Ordner nach dem Ort, an dem sie liegen: zuerst
  dieser Rechner, dann je ein Eintrag mit Symbol für jeden Server,
  Cloud-Speicher, jedes Handy und jeden verbundenen Rechner (unter dem Namen,
  den er bekommen hat). Ordner ohne Verzweigung stehen in einer Zeile statt auf
  einer Ebene je Ordner. Jede Synchronisation steht fett mit Namen und Status
  in den Farben der Liste; Quell- und Zielbaum zeigen immer dieselbe
  Synchronisation, auch bei Auswahl mit der Tastatur. Doppelklick und Eingabe
  öffnen sie, Entf löscht sie; das Kontextmenü (auch mit Umschalt+F10) richtet
  sich nach dem Eintrag: Bei einem einfachen Ordner bietet es eine neue
  Synchronisation mit diesem Ordner als Quelle oder Ziel an. Ein lokaler
  Ordner, der fehlt – gelöscht oder auf einem nicht eingesteckten Laufwerk –,
  ist mit einem Warnzeichen und „(nicht gefunden)“ markiert.
- Die **Tabellenansicht** wählt eine Zeile mit einem Klick und öffnet sie mit
  einem Doppelklick. Ein Klick auf eine Spaltenüberschrift sortiert auf- und
  absteigend, ein dritter stellt die Reihenfolge wieder her; der Status sortiert
  nach Dringlichkeit. Neue Spalten Art und Modus, ein **Filterfeld** (Strg+F),
  Eingabe, Entf, Kontextmenü und die Markierung fehlender Ordner wie im Baum.
  Mit Strg oder Umschalt gewählte Zeilen werden gemeinsam ein- oder
  ausgeschaltet oder gelöscht. Sortierung und Spaltenbreiten bleiben auch über
  einen Neustart erhalten; ein Rechtsklick auf eine Überschrift gibt die
  Breiten der automatischen Anordnung zurück.
- Die **Listenansicht** hat ein Häkchen zum Ein- und Ausschalten (auch mit der
  Leertaste), ein Statuszeichen und eine Spalte „Quelle → Ziel“ mit der
  Markierung fehlender Ordner; Doppelklick, Eingabe, Entf und das volle
  Kontextmenü wirken wie in Baum und Tabelle. Strg+↑/↓ ändert die Reihenfolge
  der Durchläufe.
- Ein Ordner, der aus dem Dateimanager auf Liste, Tabelle oder Baum gezogen
  wird, öffnet den Dialog einer neuen Synchronisation mit diesem Ordner als
  Quelle (im Zielbaum als Ziel); eine einzelne Datei ergibt eine
  Dateisynchronisation.
- Eine leere Ansicht zeigt einen Hinweis mit Schaltflächen zum Anlegen einer
  Synchronisation. Die gewählte Ansicht bleibt für den nächsten Start erhalten.
- Die Hilfe beschreibt Baum, Tabelle und Liste vollständig.
- Behoben (Windows): Die Leertaste öffnete in der Liste den Dialog, statt das
  Häkchen umzuschalten.

## 0.7.0 – 2026-12-14

- **Datei → Rechner verbinden…** verbindet zwei Rechner, auf denen AutoFileSync
  läuft – etwa PC und Laptop –, ohne SSH-Server und ohne Netzwerkfreigabe: Der
  Dialog zeigt auf beiden Rechnern einen Code aus acht Zeichen; der Code des
  einen wird auf dem anderen eingetippt, fertig. Die Rechner finden sich im
  selben Netzwerk von selbst und erkennen sich danach an ihren Zertifikaten;
  die Verbindung ist verschlüsselt. Im Dialog einer Synchronisation zeigt die
  neue Schaltfläche **Rechner…** neben Quelle und Ziel die Ordner des anderen
  Rechners. Der andere Rechner ist ein Ort wie jeder andere – mit Vorschau,
  Zwei-Wege-Synchronisation, Generationenprinzip und Protokoll – und gilt als
  nicht erreichbar, solange er aus ist oder AutoFileSync dort nicht läuft
  (Programm oder Hintergrunddienst). Bekommt er eine neue Adresse, wird er
  wiedergefunden. Verbundene Rechner können gegenseitig auf die Dateien des
  dort angemeldeten Benutzers zugreifen; **Bearbeiten → Handys und Rechner…**
  (bisher „Handys…“) listet und trennt sie. Einschränkungen: Symbolische Links
  werden auf dem anderen Rechner nicht als Verweis angelegt, Links auf Ordner
  dort werden übersprungen, und Änderungen auf dem anderen Rechner werden beim
  nächsten Durchlauf bemerkt, nicht sofort. Hilfe: „Mit einem zweiten Rechner
  synchronisieren“.
- Der Dialog einer Synchronisation ist neu gegliedert und nur noch etwa halb so
  hoch. Der Reiter „Optionen“ ist aufgelöst; jede Einstellung steht dort, wo
  ihre Frage gestellt wird: **Allgemein** (was, wohin), **Art** (wie), **Auswahl** (welche
  Dateien; bisher „Ausschlüsse“), **Schutz** (ältere Fassungen, Verschlüsselung,
  Sicherungsnachweis), **Zeitplan** (wann) und **Erweitert** (Dateivergleich).
  Quelle und Ziel haben je einen Rahmen mit einem Pfadfeld über die volle
  Breite; die Schaltflächen stehen darunter.
  Aus den Häkchen „Quelle nach dem Kopieren löschen“ und
  „Zwei-Wege-Synchronisation“ ist die **Art der Synchronisation** geworden:
  Sichern, Abgleichen in beide Richtungen oder Verschieben. Darunter stehen nur
  noch die Optionen, die es bei der gewählten Art gibt; ist eine Art wegen einer
  Einstellung auf einem anderen Reiter nicht wählbar, nennt der Dialog den
  Grund. Neue Beschriftungen: „Ältere Fassungen aufbewahren
  (Generationenprinzip)“, „Sicherungsnachweis schreiben“, „Warnen, wenn Quelle
  oder Ziel nicht erreichbar ist“ und „Pause zwischen zwei Durchläufen“. Die
  gespeicherten Einstellungen bleiben unverändert.
- Behoben (Linux, macOS): Brach ein Handy die Verbindung im falschen Moment ab,
  konnte das Programm oder der Hintergrunddienst beendet werden (SIGPIPE beim
  Schreiben auf die geschlossene Verbindung). Ein solcher Abbruch ist jetzt ein
  gewöhnlicher Verbindungsfehler.

## 0.6.0 – 2026-11-26

- **Synchronisation → Verschlüsseltes Ziel zurückholen…** holt ein ganzes
  verschlüsseltes Ziel – von einem Laufwerk, über SSH oder aus der Cloud –
  entschlüsselt in einen Ordner. Das Ziel bleibt unverändert, im gewählten
  Ordner wird nichts ersetzt, ältere Stände kommen nur auf Wunsch mit, und was
  sich nicht entschlüsseln ließ, wird am Ende genannt.
- Behoben: In der Listenansicht blieb die Kopfzeile nach einer Änderung der
  Spaltenbreiten stehen und passte nicht mehr zu den Spalten.
- **Datei → Neue Synchronisation aus Vorlage…** legt die häufigsten Fälle mit
  passenden Optionen an: Ordner sichern (ältere Fassungen bleiben, höchstens
  fünf je Datei), Ordner spiegeln, zwei Ordner gleich halten.
- Neuer **Größenfilter** auf dem Reiter Ausschlüsse: Dateien oberhalb einer
  Größe in MB werden ausgelassen – weder kopiert noch gelöscht.
- Neuer Reiter **Zeitplan** je Synchronisation: Sie läuft dann nur in einem
  Zeitraum (auch über Mitternacht) und an gewählten Wochentagen; außerhalb
  zeigt die Statuszeile „Wartet auf den Zeitplan“. Gilt für die laufende
  Synchronisation und den Hintergrunddienst, nicht für „Einmal
  synchronisieren“ und die Vorschau.
- Neue Einstellung **Übertragung über SSH und Cloud begrenzen, kB/s**: drosselt
  das Senden und Holen bei Servern und Cloud-Speichern; 0 (die Vorgabe) heißt
  unbegrenzt. Lokale Kopien bleiben ungebremst.
- Neue Option **Ziel verschlüsseln** je Synchronisation: Die Dateien liegen im
  Ziel – auf einem Datenträger, über SSH oder in der Cloud – verschlüsselt im
  offenen Format *age*; Namen, Größen und Zeiten bleiben sichtbar. Der
  Schlüssel entsteht beim ersten Einschalten, wird angezeigt und muss
  aufbewahrt werden (**Bearbeiten → Verschlüsselungsschlüssel…**: anzeigen,
  speichern, auf einem neuen Rechner einsetzen). Zurückholen über **Dateien
  wiederherstellen** oder ohne AutoFileSync mit dem Programm `age`.
  Einschränkungen: nur in eine Richtung, Quelle auf diesem Rechner, Vergleich
  nach Zeit und Größe. Wird die Option ein- oder ausgeschaltet, ersetzt der
  nächste Durchlauf die Dateien im Ziel entsprechend.
- Das **Generationenprinzip** lässt sich begrenzen: Das neue Feld **Ältere
  Stände je Datei behalten** in den Optionen einer Synchronisation hebt nur die
  jüngsten Stände auf und löscht den ältesten endgültig, sobald ein neuer
  entsteht – auch auf Zielen über SSH und in der Cloud. Etwa stündlich wird
  zudem das ganze Ziel auf die Grenze gekürzt, sodass sie auch für Dateien
  gilt, die sich nicht mehr ändern. 0 (die Vorgabe) behält wie bisher alle. Die Nummern der Stände zählen jetzt immer weiter
  (`.bak.<höchste + 1>`), statt eine Lücke zu füllen; die höchste Nummer ist
  damit stets der jüngste Stand.
- Der **Papierkorb** lässt sich befristen: **Gelöschte Dateien im Papierkorb
  behalten, Tage** in den Einstellungen löscht endgültig, was länger darin
  liegt; geprüft wird etwa stündlich, während die Synchronisation läuft, auch
  im Hintergrunddienst. 0 (die Vorgabe) behält wie bisher alles. Dateien, die
  nicht von AutoFileSync in das Verzeichnis gelegt wurden, bleiben unberührt.
- Die Listen- und die Tabellenansicht zeigen zu jeder Synchronisation eine
  Spalte **Status**: „Synchronisiert vor 5 min“, „Nicht erreichbar, zuletzt
  synchronisiert vor 3 Tagen“ oder „Fehler: 2, zuletzt fehlerfrei vor 4 h“ mit
  der ersten Fehlermeldung. Problemzeilen sind rot, ausgeschaltete grau. Der
  Status zählt auch Durchläufe des Hintergrunddienstes mit und bleibt über
  einen Neustart erhalten. Bei einem Problem nennt der Hinweistext des Symbols
  im Infobereich die betroffenen Synchronisationen. Die Listenansicht hat
  dafür Spaltenüberschriften bekommen.
- SSH-Verbindungen können sich mit einem **SSH-Schlüssel** statt mit einem
  Passwort anmelden. Der Dialog der Verbindung hat dafür das Feld
  **Schlüsseldatei**; das Passwortfeld nimmt dann die Passphrase des Schlüssels
  auf. Eine falsche Datei (öffentlicher Schlüssel, PuTTY-Format) oder eine
  falsche Passphrase wird schon beim Speichern gemeldet. Damit lassen sich auch
  Server nutzen, die Passwort-Anmeldungen abgeschaltet haben.
- Fünf Fehlerursachen werden beim Namen genannt, statt als allgemeiner Lese-
  oder Schreibfehler zu erscheinen: ein Server, dessen Schlüssel oder
  Zertifikat nicht akzeptiert wird; ein Dateiname, den das Ziel nicht annimmt
  (etwa `:` oder `?` auf FAT- und Windows-Laufwerken); ein zu langer Pfad oder
  Dateiname; eine Datei, die für das Ziel zu groß ist (z.B. über 4 GB auf
  FAT32) – bisher teils als voller Datenträger gemeldet; und ein
  Ein-/Ausgabefehler des Datenträgers. Bei einem nicht vertrauenswürdigen
  Server endet der Durchlauf der Synchronisation mit einer Meldung, und sie
  wird auch gemeldet, wenn „Warnen, wenn nicht erreichbar“ ausgeschaltet ist.
  Die übrigen vier betreffen nur die eine Datei; der Durchlauf geht weiter.

## 0.5.0 – 2026-11-18

- Neue Einstellung **Symbolische Links** je Synchronisation. Neben dem
  bisherigen Verhalten (Datei-Links als Datei kopieren, Ordner-Links
  überspringen) gibt es **Als Verweis übernehmen** – im Ziel entsteht wieder
  ein Link, auch über SSH und bei Zwei-Wege-Synchronisation – und **Dem Link
  folgen**, das auch den Inhalt hinter Ordner-Links kopiert, mit Schutz vor
  Links, die im Kreis oder in den Zielordner führen. Ziele ohne symbolische
  Links (Cloud-Speicher, FAT-Laufwerke) überspringen Verweise mit einer Warnung
  je Durchlauf. Bestehende Synchronisationen behalten das bisherige Verhalten.
- Symbolische Links, die in Systemverzeichnisse führen (unter Linux `/proc`,
  `/sys`, `/dev`, `/run`, `/snap`) oder auf ein Gerät zeigen, werden
  übersprungen und einmal pro Durchlauf gemeldet. Bisher wurde ein solcher
  Link auf eine Datei als deren Inhalt kopiert.
- Behoben: Ein symbolischer Link, der ins Leere führt (Ziel gelöscht oder Link
  im Kreis), galt als fehlende Datei. Mit „Gelöschte Dateien im Ziel ebenfalls
  löschen“ oder Zwei-Wege-Synchronisation wurde dann die gleichnamige Datei im
  Ziel gelöscht oder durch den Link hindurch an eine fremde Stelle kopiert. Ein
  solcher Link wird jetzt übersprungen und einmal als Warnung gemeldet.
- Lässt sich nach dem Kopieren die Dateizeit oder lassen sich die Dateirechte
  nicht setzen, steht das als Fehler im Bericht; bisher galt der Durchlauf als
  fehlerfrei. Die Kopie zählt trotzdem. Der nächste Durchlauf gleicht die
  Dateizeit an, ohne erneut zu kopieren – auch bei einer Zieldatei mit gleichem
  Inhalt, die nur eine neuere Zeit trägt.
- Fehlende Verzeichnisse: Ist bei einer Zwei-Wege-Synchronisation der ganze
  Zielordner verschwunden (umbenannt, verschoben, Freigabe neu angelegt), wird
  er neu angelegt und aus der Quelle gefüllt; bisher konnte das als Löschung
  aller Dateien gelten und die Quelle leeren. Ein gelöschter Unterordner oder
  eine gelöschte Datei wird weiterhin auf der anderen Seite gelöscht.
- Behoben (Linux, macOS): Eine Synchronisation, deren Zielordner noch nicht
  existiert, lief nie an („Quelle oder Ziel nicht erreichbar“). Der Zielordner
  wird jetzt angelegt, sofern der Ordner darüber vorhanden ist. Fehlt mehr als
  der Zielordner selbst oder ist das Laufwerk nicht eingehängt, gilt das Ziel
  weiter als nicht erreichbar, und auf einem nicht eingehängten Laufwerk werden
  auch keine Unterordner mehr angelegt.
- Das Protokoll unterscheidet „Verzeichnis existiert nicht“ von „Datei
  existiert nicht“.
- Behoben: Konnte eine Quelldatei wegen fehlender Rechte am Quellordner nicht
  abgefragt werden („Zugriff verweigert“), galt sie als nicht vorhanden. Mit
  „Gelöschte Dateien im Ziel ebenfalls löschen“ wurde dann ihre Kopie im Ziel
  gelöscht, bei einem ganzen Ordner ohne jede Fehlermeldung. Eine Datei, die
  sich nicht abfragen lässt, wird jetzt weder kopiert noch gelöscht; der
  Durchlauf meldet sie mit Namen und Grund als Fehler.
- Behoben: Ließ sich beim Vergleich nach Inhalt eine der beiden Dateien nicht
  öffnen (von einem anderen Programm gesperrt oder ohne Leserecht), galt das
  als „Inhalt verschieden“. Daraus wurde ein Kopierversuch in jedem Durchlauf
  oder, bei Zwei-Wege-Synchronisation, eine Konfliktkopie gleicher Dateien.
  Jetzt bleibt alles unverändert, und der Durchlauf nennt die Datei und den
  Grund („Datei ist von einem anderen Programm gesperrt“, „Zugriff
  verweigert“).
- Vor dem Kopieren wird geprüft, ob sich die Quelle öffnen lässt; erst dann
  wird das alte Ziel angefasst. Statt „Kopieren fehlgeschlagen“ nennt die
  Meldung die Datei und den Grund, auch bei einem gesperrten Ziel.
- Behoben: Ließ sich ein Zielordner nicht anlegen, versuchte der Durchlauf
  trotzdem jeden Unterordner und jede Datei darunter und meldete jeden
  einzeln – bei einem großen Baum Tausende Fehler aus einer Ursache. Jetzt
  wird dieser Ordner mit einer Meldung übersprungen, die den Grund nennt
  (etwa „Zugriff verweigert“ oder dass eine Datei gleichen Namens im Weg
  steht); der Rest wird weiter synchronisiert.
- Fehlermeldungen nennen den Grund: beim Schreiben einer Datei (zum Beispiel
  ein voller Datenträger), beim Anlegen eines Ordners und wenn sich ein Ordner
  nicht auflisten lässt. Ein Zielordner, der sich nicht auflisten ließ, galt
  bei der Zwei-Wege-Synchronisation bisher stillschweigend als leer.
- Voller Datenträger: Vor dem Kopieren wird geprüft, ob die Datei auf das
  Ziel passt. Passt sie nicht, bleibt das alte Ziel unberührt; bisher wurde es
  beiseitegelegt, bis zum Platzmangel geschrieben und dann zurückgeholt. Der
  Durchlauf kopiert weiter, was noch passt, und führt Löschungen aus. Alle
  Dateien, die nicht passen, stehen in einer einzigen Meldung („Kein
  Speicherplatz mehr auf dem Datenträger“) mit Anzahl und benötigtem Platz
  statt in einer Meldung je Datei.
- Bricht ein ganzer Durchlauf mit einem unerwarteten Fehler ab, erscheint das
  jetzt als Hinweis im Programm und nicht mehr nur im Protokoll.
- Cloud-Ordner als Ziel: Im Dialog einer Synchronisation steht neben dem Ziel
  „Cloud…“. Die Schaltfläche zeigt die Ordner, die die Programme der
  Cloud-Anbieter auf dem Rechner angelegt haben (Dropbox und Nextcloud überall,
  OneDrive und Google Drive unter Windows, dazu iCloud Drive und alle Anbieter
  aus `~/Library/CloudStorage` unter macOS), und öffnet die Verzeichniswahl
  gleich darin. AutoFileSync kopiert dorthin, das Hochladen übernimmt das
  Programm des Anbieters; ein Konto oder eine Anmeldung in AutoFileSync ist
  nicht nötig. Ist kein solches Programm installiert, nennt ein Hinweis, was
  fehlt.

- Dateien wiederherstellen: „Synchronisation → Dateien wiederherstellen…“ zeigt
  in einer Liste, was AutoFileSync in den Papierkorb gelöscht hat und welche
  früheren Fassungen das Generationenprinzip aufbewahrt, mit Suche nach Datei
  und Ordner. „Wiederherstellen“ legt die Auswahl dorthin zurück, wo man mit ihr
  arbeitet: Dateien aus einem Ziel kommen in die Quelle, damit die nächste
  Synchronisation sie nicht wieder entfernt. Eine vorhandene Datei wird dabei
  nie überschrieben; ist der Name vergeben, bekommt die wiederhergestellte Datei
  das Datum in den Namen. „Wiederherstellen nach…“ legt sie in einen gewählten
  Ordner. Ziele über SSH und auf dem Handy werden nicht durchsucht.

- WebDAV: Server, die WebDAV sprechen (Nextcloud, ownCloud, viele NAS und
  Webhoster), lassen sich als Quelle oder Ziel verwenden, auch für
  Zwei-Wege-Synchronisation, Generationenprinzip und Löschen im Ziel.
  „Datei → Neue WebDAV-Verbindung…“ fragt nach Adresse, Benutzer und Passwort
  und prüft die Verbindung; danach steht der Server neben den SSH-Verbindungen
  zur Wahl. Die Schaltfläche heißt deshalb jetzt „Server…“ und die Verwaltung
  „Server-Verbindungen…“. Die Adresse muss mit https:// beginnen. Nextcloud und
  ownCloud übernehmen die Änderungszeit hochgeladener Dateien, andere Server
  nicht; dort meldet das Protokoll das einmal je Programmlauf. Neue
  Abhängigkeit: libcurl.
- OneDrive (vorbereitet): „Datei → Neue OneDrive-Verbindung…“ meldet im Browser
  bei Microsoft an, mit einem privaten Konto oder einem Geschäfts- oder
  Schulkonto, und macht das OneDrive als Quelle oder Ziel wählbar, mit
  Zwei-Wege-Synchronisation, Generationenprinzip und Löschen im Ziel.
  AutoFileSync sieht dort alle Dateien (Zugriff `Files.ReadWrite`); Gelöschtes
  landet im Papierkorb von OneDrive. Die Kennung der bei Microsoft
  registrierten App wird wie bei Google beim Bauen übergeben
  (`AFS_MICROSOFT_CLIENT_ID`, etwa aus `microsoft-client.cmake`); ohne sie
  meldet der Menüeintrag, dass OneDrive noch nicht eingerichtet ist.
- Dropbox (vorbereitet): „Datei → Neue Dropbox-Verbindung…“ meldet im Browser
  bei Dropbox an und macht die Dropbox als Quelle oder Ziel wählbar, mit
  Zwei-Wege-Synchronisation, Generationenprinzip und Löschen im Ziel.
  AutoFileSync sieht dort alle Dateien (Zugriffstyp „Full Dropbox“). Der
  App-Key der bei Dropbox registrierten App wird beim Bauen übergeben
  (`AFS_DROPBOX_APP_KEY`, etwa aus `dropbox-client.cmake`); ohne ihn meldet
  der Menüeintrag, dass Dropbox noch nicht eingerichtet ist.
- S3: Speicherdienste mit S3-Schnittstelle (Amazon S3, Backblaze B2, Wasabi,
  MinIO und andere) lassen sich als Quelle oder Ziel verwenden, mit
  Zwei-Wege-Synchronisation, Generationenprinzip und Löschen im Ziel.
  „Datei → Neue S3-Verbindung…“ fragt nach Endpunkt, Region und den beiden
  Schlüsseln und prüft die Verbindung; der Speicherbereich (Bucket) wird
  danach wie ein Ordner gewählt. Die Änderungszeit einer Datei wird als
  Metadatum `mtime` mitgespeichert, wie rclone es tut. Große Dateien gehen in
  Teilen hoch. S3 hat keinen Papierkorb: Gelöschtes ist weg, außer der
  Anbieter führt Versionen. Eine Registrierung beim Anbieter des Programms ist
  hier nicht nötig.
- Behoben: Die Anmeldung an einer Nextcloud scheiterte mit „HTTP 405“, wenn
  die Adresse des Servers statt der WebDAV-Adresse eingetragen war. Die
  Verbindungsprüfung findet die WebDAV-Adresse bei Nextcloud und ownCloud jetzt
  selbst und ergänzt ein fehlendes https://.
- Google Drive (vorbereitet): „Datei → Neue Google-Drive-Verbindung…“ meldet
  im Browser bei Google an und macht das Laufwerk danach als Quelle oder Ziel
  wählbar, mit Zwei-Wege-Synchronisation, Generationenprinzip und Löschen im
  Ziel. AutoFileSync sieht nur Dateien und Ordner, die es selbst angelegt hat
  (Zugriff `drive.file`); Gelöschtes landet im Papierkorb von Google Drive.
  Die Kennung des bei Google registrierten Clients steht nicht im Quelltext,
  sondern wird beim Bauen übergeben (`AFS_GOOGLE_CLIENT_ID` und
  `AFS_GOOGLE_CLIENT_SECRET`, etwa aus einer nicht eingecheckten Datei
  `google-client.cmake`); ohne sie meldet der Menüeintrag, dass Google Drive
  noch nicht eingerichtet ist.
- Behoben: Wurde dieselbe Datei innerhalb einer Millisekunde zweimal in den
  Papierkorb gelöscht, ersetzte die zweite dort die erste. Jede Löschung
  bekommt jetzt einen eigenen Eintrag, und der Papierkorb ersetzt grundsätzlich
  keinen vorhandenen Eintrag mehr.

## 0.4.0 – 2026-10-22

- Handys lassen sich mit AutoFileSync verbinden: „Datei → Handy verbinden…“
  zeigt einen QR-Code, die Android-App scannt ihn, und das Handy erscheint
  unter „Bearbeiten → Handys…“. PC und Handy prüfen sich danach gegenseitig
  über Zertifikate; der Code ist zehn Minuten und nur einmal gültig. Die App
  (`AFS_Android/`) zeigt vorerst nur den Stand der Verbindung; Synchronisationen
  mit dem Handy folgen in einer späteren Version (`doc/ANDROID-CONCEPT.md`).
- Synchronisation mit dem Handy: Ein verbundenes Handy steht im Dialog einer
  Synchronisation als Ort zur Wahl („Handy…“, mit den üblichen Ordnern wie
  DCIM/Camera), und nach dem Verbinden bietet eine Seite Vorlagen an: Fotos
  auf dem PC sichern, einen Ordner gleich halten, Musik aufs Handy. Der
  Durchlauf läuft, wenn die App sich meldet („Jetzt synchronisieren“); sie
  öffnet dafür kurz einen Dateiserver mit Einmalpasswort, dessen Schlüssel
  beim Verbinden festgelegt wurde. SSH-Verbindungen kennen jetzt einen Port
  (`port` in der Konfiguration, Standard 22). Übertragungen über SSH schicken
  mehrere Anfragen gleichzeitig und sind im WLAN um ein Vielfaches schneller.
- Das Handy synchronisiert im Hintergrund: alle 30 Minuten, kurz nach neuen
  Fotos und auf Knopfdruck, wahlweise nur im WLAN und nur beim Laden, mit
  Fortschritt in der Benachrichtigung. Neue Dateien erscheinen danach gleich in
  Galerie und Musik-App. Hat der PC eine neue Adresse bekommen, findet das
  Handy ihn selbst wieder (UDP-Port 52381 muss in der Firewall offen sein).
- Der Hintergrunddienst nimmt Handys an, sobald eines verbunden ist, auch ohne
  angemeldeten Benutzer; „Handy verbinden…“ funktioniert auch, während er läuft.
- Aufs Handy kopierte Dateien entstehen zuerst unter einem vorläufigen Namen und
  sind erst vollständig sichtbar; ein abgebrochener Abgleich hinterlässt keine
  halben Fotos oder Lieder mehr. SSH-Verbindungen haben im Dialog ein Feld für
  den Port. Die Android-App gibt es in allen sieben Sprachen, die Hilfe hat
  eine Seite zum Handy. Der Windows-Installer gibt den Handy-Port in der
  Firewall frei (nur im lokalen Netz), das Debian-Paket bringt ein ufw-Profil
  mit (`sudo ufw allow AutoFileSync`).
- Zwei-Wege-Synchronisation merkt sich nach jedem Durchlauf den Stand beider
  Seiten (Abgleichszustand, eine Datei je Synchronisation im Unterordner
  `state` neben der Konfiguration, gemeinsam für Programm und
  Hintergrunddienst). Damit wird eine auf einer Seite gelöschte Datei auf der
  anderen ebenfalls gelöscht, statt von dort zurückzukommen; das gilt auch für
  ganze Verzeichnisse, und ein nur im Ziel vorhandener Ordner wird in die
  Quelle übernommen. Eine seit der Löschung bearbeitete Datei gewinnt und
  wird zurückkopiert, mit Warnung im Protokoll. Auf beiden Seiten bearbeitete
  Dateien werden nicht überschrieben, sondern als Fehler gemeldet. Welche
  Seite sich geändert hat, entscheidet der Vergleich mit dem letzten Stand,
  nicht mehr allein die Änderungszeit. Der erste Durchlauf nach dem Update
  kennt noch keinen Stand und verhält sich wie bisher.
- Umbenannte oder verschobene Dateien werden auf der anderen Seite ebenfalls
  umbenannt statt neu übertragen und unter dem alten Namen gelöscht, auch
  über SSH. Für Einweg-Synchronisationen gibt es dafür die neue Option
  „Umbenennen und Verschieben erkennen“ (`trackMoves` in der Konfiguration),
  die zusammen mit „Gelöschte Dateien im Ziel ebenfalls löschen“ wirkt.
- Die Vorschau zeigt Löschungen in der Quelle (rot) und Umbenennungen mit
  altem und neuem Namen; Löschungen werden am Ende eines Durchlaufs
  ausgeführt.
- Im Dialog einer Synchronisation erklärt ein Hinweis bei eingeschalteter
  Zwei-Wege-Synchronisation, dass Löschungen und Umbenennungen übernommen
  werden. Die Hilfe beschreibt die Zwei-Wege-Synchronisation im Einzelnen,
  in allen sieben Sprachen.
- Der Assistent weiß, wie viele Dateien der Abgleichszustand einer
  Zwei-Wege-Synchronisation kennt.
- Wird eine Synchronisation gelöscht, verschwindet ihr Abgleichszustand mit.
- Änderungen werden sofort übernommen: Bei fortlaufender Synchronisation und
  im Hintergrunddienst beobachtet AutoFileSync die lokalen Verzeichnisse einer
  Synchronisation (inotify unter Linux, FSEvents unter macOS,
  ReadDirectoryChangesW unter Windows) und startet den Durchlauf, sobald eine
  Änderung zwei Sekunden Ruhe hatte, statt bis zum nächsten Takt zu warten.
  Ohne Änderung läuft alle zehn Minuten ein vollständiger Durchlauf als
  Sicherheitsnetz. Neue Option „Änderungen sofort übernehmen“ (`watchChanges`),
  für neue Synchronisationen voreingestellt; bestehende behalten ihren Takt.
  Verzeichnisse über SSH und Netzlaufwerke ohne Benachrichtigung bleiben beim
  Takt.
- SSH: Ein Durchlauf meldet sich je Konto einmal an und nutzt die Verbindung
  für alle Dateien, statt für jedes Auflisten, Prüfen, Kopieren und Löschen eine
  eigene Sitzung aufzubauen. Läufe über SSH sind damit um ein Vielfaches
  schneller, und Server, die viele Anmeldungen als Angriff werten, bleiben
  ruhig. Unter Windows (libssh2) bleibt es vorerst bei einer Sitzung je
  Vorgang.
- Konflikte lösen sich selbst: Wurde eine Datei seit dem letzten Abgleich auf
  beiden Seiten geändert, gewinnt die zuletzt geänderte Fassung (bei gleicher
  Zeit die Quelle), und die andere bleibt auf beiden Seiten als Konfliktkopie
  mit Datum und Rechnername erhalten, etwa `Bericht (Konflikt 2026-10-20,
  laptop).docx`. Protokoll und die Meldung nach dem Lauf nennen die Kopie. Die
  neue Option „Bei Konflikten beide Fassungen behalten“ (Vorgabe ein,
  `conflictCopies`) schaltet auf das bisherige Verhalten zurück: nichts
  überschreiben, Fehler melden.
- Schutz vor Massenlöschung: Würde ein Durchlauf mehr als die Hälfte der
  bekannten Dateien einer Synchronisation löschen (mindestens zehn), etwa weil
  das Ziel geleert oder der Datenträger ausgetauscht wurde, verweigert er alle
  Löschungen, meldet das im Protokoll, im Sicherungsnachweis und nach „Einmal
  synchronisieren“ und lässt beide Seiten unverändert. Die Vorschau zeigt die
  Löschungen weiterhin; „Jetzt synchronisieren“ aus der Vorschau führt sie als
  ausdrückliche Bestätigung aus. Der Hintergrunddienst verweigert sie, bis das
  geschehen ist.

## 0.3.0 – 2026-10-18

- macOS: Ob ein Datenträger eingehängt ist, wird über die Liste der
  eingehängten Dateisysteme des Systems geprüft; bisher las das Programm dafür
  `/proc/mounts`, das es unter macOS nicht gibt, und hielt jeden Datenträger
  für nicht vorhanden.
- Einträge der Hilfe mit Umlauten oder Akzenten erscheinen im
  Inhaltsverzeichnis und im Index; bisher standen dort leere Zeilen.
- Ist Quelle oder Ziel nicht erreichbar, etwa eine nicht angeschlossene
  externe Festplatte, ist das kein Fehler mehr, sondern eine Warnung für diese
  Synchronisation. Die neue Option „Warnung bei nicht vorhandenem Laufwerk oder
  SSH-Verbindung“ (Vorgabe ein, `warnIfUnreachable` in der Konfiguration)
  entscheidet: Ein, steht die Warnung im Log, in der Meldung nach „Einmal
  synchronisieren“ und im Sicherungsnachweis; aus, bleibt nur ein Info-Eintrag
  im Log – für eine Sicherungsplatte, die nur ab und zu angeschlossen ist.
- Synchronisation → Vorschau… zeigt, was ein Lauf tun würde, ohne etwas zu
  verändern: jeder geplante Schritt (kopieren, verschieben, zurückkopieren,
  im Ziel löschen) mit Synchronisation, Datei und Größe, Löschungen rot. Was
  nicht verglichen werden konnte, weil Quelle oder Ziel fehlt, nennt die
  Vorschau ebenfalls. „Jetzt synchronisieren“ startet von dort einen einzelnen
  Lauf. Auch der Assistent kann die Vorschau als Befehl vorschlagen.
- Beim Kopieren auf einen SSH-Server behält die Datei die Rechte der Quelle
  (Lesen, Schreiben, Ausführen für Besitzer, Gruppe und andere), so wie es beim
  Kopieren vom Server schon der Fall war. Bisher kam sie dort nur für den
  SSH-Benutzer lesbar an, ein Skript verlor sein Ausführungsrecht.
- Der SSH-Verzeichnisdialog zeigt die Änderungszeit der Einträge wie überall
  sonst als Ortszeit auf die Sekunde genau; bisher stand dort die Weltzeit mit
  neun Nachkommastellen.
- Kann die alte Zieldatei vor dem Kopieren nicht beiseitegelegt werden, etwa in
  einem schreibgeschützten Zielverzeichnis, zählt das jetzt als Fehler des
  Laufs und erscheint im Sicherungsnachweis; bisher stand es nur im Log.
- Im Dialog einer Synchronisation sperren sich Optionen gegenseitig, die
  zusammen keinen Sinn ergeben: „Quelle nach dem Kopieren löschen“ gegen
  Zwei-Wege-Synchronisation und „Gelöschte Dateien im Ziel ebenfalls löschen“,
  Zwei-Wege-Synchronisation gegen „Kopieren, auch wenn Zieldatei neuer ist“,
  und Letzteres braucht den Vergleich nach Zeit oder Größe. Nach jedem Klick
  wird der Zustand aller Optionen neu geprüft; die Hilfe nennt die Sperren.
- Vater-Sohn-Prinzip: Die aufbewahrten Generationen (`name.bak.1`, `name.bak.2`, …)
  im Ziel werden nicht mehr als Nur-im-Ziel-Dateien behandelt. Bisher löschte
  „Löschen im Ziel“ sie im selben Durchlauf wieder, und die Zwei-Wege-
  Synchronisation kopierte sie in die Quelle zurück.
- Abbrechen während eines Uploads über SSH entfernt die halb übertragene Datei
  auf dem Server; bisher blieb sie dort liegen.
- Die Hilfe gibt es in allen Sprachen der Oberfläche: Deutsch, Englisch,
  Spanisch, Französisch, Italienisch, Polnisch und Ukrainisch. Sie erscheint in
  der Sprache, die das Programm anzeigt, und wechselt mit, wenn die Sprache in
  den globalen Einstellungen umgestellt wird. Auch der Assistent liest die Hilfe
  in dieser Sprache.
- Assistent: Er kann auch Befehle vorschlagen – einmal synchronisieren,
  Synchronisation starten oder stoppen, Hintergrunddienst starten oder stoppen,
  Log-Datei anzeigen. Der Knopf trägt den Namen aus dem Menü und führt den
  Menübefehl aus; ist er gerade nicht möglich, sagt das Programm warum.
- Assistent: Er weiß, wann jede Synchronisation zuletzt lief, ob Quelle und
  Ziel dabei erreichbar waren und welcher Fehler zuerst auftrat, außerdem ob
  das Programm gerade synchronisiert und ob der Hintergrunddienst läuft. So
  kann er Fragen wie „Warum ist mein Ziel nicht aktuell?“ begründen.
- Assistent: Fragen wie „Wie stelle ich die Sprache um?“ beantwortet er mit
  dem passenden Abschnitt der Hilfe und nennt die Hilfeseite.
- Assistent: Ein langes Gespräch lässt seine ältesten Runden weg, statt jede
  weitere Frage mit „Unterhaltung zu lang“ abzulehnen, bis das Programm neu
  gestartet wird. **Neues Gespräch** im Chatfenster beginnt von vorn.
- Assistent: Fragen nach dem Protokoll werden in jeder Sprache erkannt
  („journal“, „registro“, „dziennik“, „журнал“ …), nicht nur auf Deutsch und
  Englisch; nur dann bekommt er den Auszug aus der Logdatei.
- Der Datumsvergleich hat eine einstellbare Toleranz (Reiter Optionen, Vorgabe
  2 Sekunden). Bisher galt eine Datei auf einem NTFS-, exFAT- oder
  FAT-Datenträger bei jedem Durchlauf als geändert, weil das Ziel die
  Änderungszeit gröber speichert als die Quelle, und wurde immer wieder
  kopiert.
- Der Fortschrittsbalken bewegt sich auch innerhalb einer Datei: Er zeigt die
  fertigen Dateien plus den schon kopierten Anteil der laufenden Datei, auch
  über SSH. Abbrechen wirkt mitten in einer großen Datei und lässt keine halbe
  Datei im Ziel zurück. Während „Einmal synchronisieren“ die Dateien zählt,
  zeigt der Mauszeiger die Wartesanduhr.
- Die Oberfläche folgt den Plattformregeln enger: Tastenkürzel für Neu,
  Öffnen, Speichern, Speichern als, Einstellungen, Beenden und Hilfe;
  Menüpunkte, die einen Dialog öffnen, enden mit „…“; Bestätigungen fragen
  mit „Löschen“, „Überschreiben“ bzw. „Speichern“/„Nicht speichern“ statt
  Ja/Nein, und Abbrechen ist die Vorgabe. Unter macOS stehen „Einstellungen…“
  und „Info“ im Programm-Menü, das Fenster zeigt ungespeicherte Änderungen im
  Schließen-Knopf, und das Info-Fenster ist das native.
- Dialoge nach den Plattformregeln: Feldbeschriftungen enden mit Doppelpunkt,
  die Knöpfe „...“ und „ssh“ heißen „Auswählen…“ und „SSH…“, der Log-Level ist
  ein Aufklappmenü, die globalen Einstellungen lassen sich abbrechen, und jede
  Meldung trägt ihr Symbol und erscheint vor dem richtigen Fenster. Der Hinweis
  auf den minimierten Start und auf ein fehlendes Hilfebuch kommt als
  Systembenachrichtigung statt als Dialog, der sich von selbst schließt.
- Die Werkzeugleiste beginnt mit „Neue Synchronisation“. Im Menü Datei stehen
  „Neue Synchronisation…“ und „Neue SSH-Verbindung…“ direkt. Im Dialog einer
  Synchronisation bilden die Vergleichskriterien eine eigene Gruppe. Dialoge
  und Tabelle skalieren mit der Bildschirmauflösung, die Tabellenköpfe nutzen
  die Systemschrift, und die Wurzel der Baumansicht heißt „Dieser Computer“
  statt „PC“.
- Konfiguration und Sicherungsnachweise stehen lesbar in der Datei: Zeichen wie
  kyrillische Buchstaben erscheinen als sie selbst statt als `\u0423…`, und
  Emoji in Namen gehen nicht mehr verloren.
- Der Benutzer, unter dem der Hintergrunddienst läuft, darf ihn ohne
  Administratorpasswort starten und stoppen: Das Debian-Paket legt dafür eine
  polkit-Regel an, der Windows-Installer gibt dem Dienstkonto die Rechte am
  Dienst.
- Die Konfiguration wird als UTF-8 geschrieben. Unter Linux und macOS ließ sie
  sich bisher nicht speichern, sobald Name oder Pfad einer Synchronisation
  einen Umlaut enthielt.
- Sicherungsnachweise werden als UTF-8 geschrieben. Bisher entstand kein
  Nachweis, wenn Name oder Pfad einer Synchronisation einen Umlaut enthielt,
  und in Französisch und Polnisch gar keiner.
- Die globalen Einstellungen haben eine Sprachauswahl. Die gewählte Sprache
  gilt sofort, steht in der Konfiguration und gilt bei jedem Start, auch für
  den Hintergrunddienst; ohne Auswahl gilt die Sprache des Betriebssystems.
- Ein Zahnrad rechts in der Werkzeugleiste öffnet die globalen Einstellungen.
- Übersetzungen ins Spanische, Französische, Italienische, Polnische und
  Ukrainische (`po/es.po`, `po/fr.po`, `po/it.po`, `po/pl.po`, `po/uk.po`);
  sie gelten, wenn die Umgebung die Sprache einstellt, z.B. `LANGUAGE=pl`.
- In einer Sprache ohne eigene Übersetzung (z.B. Schwedisch) erscheinen die
  Meldungen auf Englisch statt als technische Schlüssel wie
  `source_dir_not_reachable`.

## 0.2.0 – 2026-10-09

- macOS: Der Hintergrunddienst steckt im Programmbündel und damit im
  Disk-Image; Start im Menü Hintergrunddienst schreibt den LaunchAgent selbst,
  Stop entfernt ihn wieder. Bisher musste er aus den Quellen gebaut und von
  Hand eingerichtet werden und blieb bei Updates auf dem alten Stand.
- Windows: Der Hintergrunddienst wird mit dem Programm gebaut und vom
  Installationspaket als Dienst eingerichtet, beim Entfernen gestoppt und mit
  entfernt; eine Seite des Installationsprogramms fragt nach dem Konto, unter
  dem er laufen soll. Zuvor lief auf Windows ein alter, von Hand registrierter
  Stand, dem die Kennzeichnung der Logzeilen (G/D) und die übrigen
  Verbesserungen des Dienstes fehlten.
- Der Hintergrunddienst übernimmt eine gespeicherte Konfiguration von selbst,
  statt bis zum nächsten Neustart mit dem alten Stand zu arbeiten.
- Jede Änderung der Konfiguration wird sofort gespeichert; Datei → Speichern
  bleibt nur zum Nachholen eines fehlgeschlagenen Schreibens anwählbar.
- Der Fenstertitel zeigt "(nicht gespeichert)", solange eine Änderung nicht in
  der Datei steht; der Start des Hintergrunddienstes fragt dann vorher, ob
  gespeichert werden soll (Ja/Nein/Abbrechen).
- Das Hauptfenster wird nicht mehr bei jedem Start breiter; Größe und Position
  werden auf den Bildschirm beschnitten, auch wenn der zuletzt benutzte
  Monitor fehlt.
- Windows: Das Kürzen der gemeinsamen Logdatei beim Start scheitert nicht mehr
  mit "Zugriff verweigert", während der Hintergrunddienst sie offen hält.
- Bauen: Die Skripte liegen in `scripts/`, die Dokumente in `doc/`; der
  CMake-Build packt das Hilfebuch `help.htb` selbst.

## 0.1.0 – 2026-09-24

- Alle Texte der Oberfläche und des Synchronisationskerns kommen aus
  Sprachkatalogen (Deutsch, Englisch); die Sprache folgt der Umgebung, z.B.
  `LANGUAGE=en`.
- Lizenz: GNU GPL v3 oder neuer (`LICENSING.md`), Lizenz-Header in allen
  Quelldateien, Hinweise zu Komponenten Dritter, Lizenzseite im
  Windows-Installationsprogramm.
- Meldungen eines Einzellaufs erscheinen nach den Filtern Fehler/Warnung/Info
  in einer Zusammenfassung.
- Die Statuszeile zeigt durchgehend, was die Synchronisation tut.
- 94 GUI-Tests decken jede Hilfeseite ab; dabei behoben: Stopp ohne aktiven
  Lauf, wirkungsloses Abbrechen im Fortschrittsdialog, doppelte Fehlerbox beim
  fehlenden Editor, Hilfe-Knopf der Werkzeugleiste, Stillstand durch ein
  schlafendes Netzlaufwerk.
