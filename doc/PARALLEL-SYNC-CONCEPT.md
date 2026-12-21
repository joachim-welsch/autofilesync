# Konzept: Parallele Synchronisation

Stand: 21.12.2026 · Status: Entscheidungen getroffen, Schritt 0 bis 3 umgesetzt; offen: Schwellen der Stufe 3 messen, Windows-Zweig bauen und testen

## 1. Ziel

Mehrere Synchronisationen (Sync-Items) laufen gleichzeitig, statt nacheinander
in einem einzigen Thread. Ein großes Backup auf einen langsamen Server hält die
übrigen Items nicht mehr auf. Große Übertragungen über langsame Verbindungen
nutzen freie Workerthreads zusätzlich.

Die Funktion ist in den Einstellungen schaltbar, die Anzahl der Workerthreads
dort einstellbar. GUI und Hintergrunddienst verwenden dieselbe Einstellung.

Leitlinien (aus CLAUDE.md, in dieser Reihenfolge):

1. Robustheit: Parallelität darf kein einziges Ergebnis verändern. Was heute
   nacheinander richtig ist, bleibt richtig; im Zweifel wird nacheinander
   gearbeitet.
2. Intuitive Bedienung: ein Schalter, eine Zahl mit sinnvoller Vorgabe.
3. Benutzerfreundlichkeit: Fortschritt und Meldungen bleiben je Item lesbar.
4. Geschwindigkeit.

## 2. Ausgangslage

`Synchronize` startet einen Thread, der in `sync_items()` alle Items der
Konfiguration nacheinander abarbeitet. Der Code ist bereits weitgehend
**threadgebunden** geschrieben, und darauf baut das Konzept auf:

| Zustand | heute | Folge für Parallelität |
|---|---|---|
| `SyncReportGuard`, `SyncPlanGuard` | `thread_local` | passt, wenn ein Item vollständig auf einem Thread läuft |
| `SshSessionScope` (Sitzungspool) | `thread_local` | passt; eine Sitzung wird nie von zwei Threads benutzt |
| `HttpClient` (curl-Handle), `failure_reason` in SyncFileSsh | `thread_local` | passt |
| `Config`, `Logging`, `RecycleBin`, `MountedDrives`, `ReportedOnce`, `first_refusal` | Mutex | passt |
| `Synchronize::stop_`, `stopping()` | prozessweites Atomic | passt, stoppt alle Worker |

Folgende Stellen sind dagegen nur richtig, solange genau ein Thread
synchronisiert. Sie müssen **vor** dem ersten parallelen Lauf beseitigt werden:

| Stelle | Problem |
|---|---|
| `count_files_` wird als `std::size_t &` an `SyncDir`/`SyncFile`/`SyncTree` gereicht | Datenrennen beim Zählen |
| `notes_`, `unreachable_`, `item_reachable_`, `known_files_`, `generations_pruned_`, `ssh_target_dir_cache_` | ungeschützt („only touched by the worker thread“) |
| `plan_` mit einem `SyncPlanGuard` für den ganzen Lauf | der Guard gilt nur auf dem Thread, der ihn anlegt |
| `SshSessionScope` einmal je Lauf in `sync_items()` | gilt ebenfalls nur für den anlegenden Thread |
| `CheckPath::refusal_` (Ergebnis des letzten Aufrufs als Member) | zwei Items überschreiben sich den Grund |
| `transfer_limit::pace()` mit `thread_local`-Zustand, curl-Limit je Handle | **N Worker übertragen mit dem N-fachen des eingestellten Limits** |
| `messages_` und `copied_bytes_` | ein Fortschritt für „die eine“ aktuelle Datei |
| Rückfrage bei unbekanntem Host-Schlüssel (`unknown_key_accepted`) | zwei Worker könnten gleichzeitig fragen |

## 3. Grundentscheidung: Was läuft parallel?

| Variante | Vorteile | Nachteile |
|---|---|---|
| **A: Items parallel, jedes Item vollständig auf einem Worker** (Stufe 1 und 2) | Nutzt die vorhandene Threadbindung. Reihenfolge innerhalb eines Items (Zwei-Wege-Zustand, verschobene Löschungen, Umbenennungen) bleibt unverändert. Fehler bleiben auf ein Item begrenzt. | Ein einzelnes großes Item wird nicht schneller. |
| **B: Große Datei in Abschnitten über mehrere Worker** (Stufe 3) | Beschleunigt genau den Fall „große Datei, langsame Verbindung“. | Nur für Wege möglich, die Schreiben an beliebiger Stelle erlauben; braucht eigene Sitzungen je Abschnitt. |
| C: Dateien eines Baums parallel | Größter Gewinn bei vielen kleinen Dateien auf entfernten Servern. | Greift in die Reihenfolge von `SyncTree`/`SyncState` ein (Umbenennungen, Massenlöschschutz, Konfliktkopien). Hohes Risiko. |

Empfehlung: **A, danach B. C wird nicht umgesetzt**, solange Robustheit vor
Geschwindigkeit steht.

## 4. Sicherheitsprinzipien

1. **Nichts teilen.** Ein Item-Lauf bekommt seine Eingaben als Kopie und gibt
   ein Ergebnisobjekt zurück. Der Koordinator (der heutige Synchronize-Thread)
   ist der einzige, der die Ergebnisse zusammenführt. Dafür wird kein Mutex
   gebraucht, also kann auch keiner vergessen werden.
2. **Ein Item, ein Thread.** Ein Item läuft von der Erreichbarkeitsprüfung bis
   zum Sicherungsnachweis auf demselben Worker. Dasselbe Item läuft nie zweimal
   gleichzeitig.
3. **Überschneidungen laufen nacheinander.** Zwei Items, deren Pfade sich
   berühren, laufen nie gleichzeitig (Abschnitt 6).
4. **Strukturierte Nebenläufigkeit.** Wer Aufgaben abgibt, wartet auf sie,
   bevor er selbst endet. Kein Thread wird abgekoppelt (`detach`), keine Aufgabe
   überlebt `Synchronize`.
5. **Kein Warten auf den Pool aus dem Pool.** Ein Worker wartet nie auf eine
   Aufgabe, die noch in der Warteschlange steht (Abschnitt 8) – damit ist eine
   Verklemmung durch erschöpfte Worker ausgeschlossen.
6. **Ausnahmen enden an der Aufgabengrenze.** Jede Aufgabe fängt alles und
   liefert den Fehler im Ergebnis; eine Ausnahme in einem `std::jthread` würde
   sonst das Programm beenden.
7. **Aus heißt wie heute.** Bei abgeschalteter Funktion arbeitet derselbe Code
   mit Breite 1 in Konfigurationsreihenfolge – es gibt nur einen Codepfad, der
   getestet werden muss, und das Verhalten ist das bisherige.
8. **Nachweis durch Werkzeuge.** Ein ThreadSanitizer-Build der Integrationstests
   ist Voraussetzung für die Freigabe jeder Stufe.

## 5. Bausteine

### 5.1 `utilities.worker_pool` (neu, Utilities)

Allgemeiner Pool ohne Bezug zur Synchronisation.

```cpp
export namespace Utilities {
class WorkerPool {
public:
  using Task = std::move_only_function<void()>;
  explicit WorkerPool(unsigned workers);
  ~WorkerPool();                 // requests stop, drains nothing, joins all
  bool try_submit(Task task);    // false when no worker is idle
  void submit(Task task);        // queues
  unsigned idle() const;
  unsigned size() const;
};
}
```

- Die Worker sind `std::jthread`; sie werden beim Anlegen gestartet und warten
  mit `std::condition_variable_any::wait(lock, stop_token, …)` auf Arbeit. Der
  Destruktor fordert den Stopp an und verbindet (`join`) alle Threads – RAII,
  kein vergessener Thread.
- Warteschlange: `std::deque<Task>` unter einem `std::mutex`. Bewusst keine
  lock-freie Struktur: die Aufgaben dauern Sekunden bis Stunden, die
  Warteschlange ist nie der Engpass, und ein Mutex ist nachweisbar richtig.
- Die Worker-Schleife fängt jede Ausnahme einer Aufgabe und protokolliert sie
  (Prinzip 6).
- Der Pool gehört `Synchronize` und lebt so lange wie dieses Objekt: im
  fortlaufenden Betrieb und im Dienst also dauerhaft, bei „Einmal
  synchronisieren“ für den Lauf.

Verwendete Sprachmittel: `std::jthread`, `std::stop_token`,
`std::stop_callback`, `std::condition_variable_any`, `std::counting_semaphore`,
`std::latch` (C++20) sowie `std::move_only_function` und `std::expected`
(C++23). `std::execution` (C++26) wird nicht verwendet.

Offener Punkt: `std::move_only_function` muss in allen drei Toolchains
vorhanden sein (g++ 15, Homebrew-llvm/libc++, MSVC). Fehlt es in libc++, wird
`Task` ein kleiner eigener nur-verschiebbarer Wrapper im selben Modul.

### 5.2 `ItemOutcome` (neu, AFS_Core)

Das Ergebnis eines Item-Laufs, als Wert:

```cpp
struct ItemOutcome {
  std::wstring item;
  std::size_t files = 0;
  bool reachable = true;
  std::optional<UnreachableItem> unreachable;
  std::vector<LogMessage> notes;
  SyncPlan plan;                         // preview only
  std::optional<std::size_t> known_files;
  std::optional<GenerationsPruned> pruned;
  std::optional<std::wstring> aborted;   // escaped exception
};
```

- `SyncBase` zählt in einen eigenen Zähler des Item-Laufs statt in
  `Synchronize::count_files_`.
- `Synchronize::note()` schreibt über einen `thread_local`-Zeiger in das
  Ergebnis des laufenden Items – dasselbe Muster wie `SyncReportGuard`.
- `SyncPlanGuard`, `SshSessionScope` und ein eigenes `CheckPath` wandern aus
  `sync_items()` in den Item-Lauf.
- Der Koordinator führt die Ergebnisse **in Konfigurationsreihenfolge**
  zusammen. Vorschau, Meldungen und „nicht erreichbar“ erscheinen damit in
  derselben Reihenfolge wie heute, unabhängig davon, welches Item zuerst fertig
  war.
- Die Gedächtnis-Maps (`item_reachable_`, `known_files_`,
  `generations_pruned_`) bleiben beim Koordinator; ein Item bekommt seinen
  Eintrag mit und liefert den neuen zurück.

### 5.3 Konfliktregel (neu, AFS_Core, reine Funktion)

`bool may_run_together(const SyncItem &, const SyncItem &)` – ohne Zustand und
damit vollständig durch Tests abdeckbar. Siehe Abschnitt 6.

### 5.4 Übertragungslimit prozessweit

`transfer_limit` bekommt einen gemeinsamen Vorrat (Token-Bucket unter einem
Mutex) statt des Zustands je Thread. Alle SFTP- und Peer-Schleifen zahlen in
denselben Vorrat ein. HTTP-Übertragungen (curl) zahlen jeden Block in den Lese-
und Schreibfunktionen aus demselben Vorrat statt über
`CURLOPT_MAX_SEND_SPEED_LARGE` je Handle; mit Limit ist ein Block höchstens
so groß, wie das Limit in einer Sekunde durchlässt, damit keine Wartezeit in
die Nähe des Stillstands-Timeouts kommt.
Damit gilt das eingestellte Limit für die Summe aller Übertragungen.

### 5.5 Fortschritt je Lauf (`afs_core.sync_progress`)

Ein fester Satz von Spuren (so viele, wie es höchstens Worker gibt): Item,
Datei, Größe, kopierte Bytes. Ein Item belegt beim Start die niedrigste freie
Spur und gibt sie am Ende frei; eine Spur ist eine Zeile des Fortschrittsdialogs
und springt deshalb nicht. Alles außer den kopierten Bytes der laufenden Datei
(ein Atomic, weil je Block geschrieben) steht unter einem Mutex. Die Zahl der
erledigten Dateien enthält auch die der laufenden Items und wird beim Schließen
einer Spur in einem Schritt umgebucht – der Balken geht nie zurück.

## 6. Welche Items dürfen gleichzeitig laufen?

Zwei Items laufen **nicht** gleichzeitig, wenn

1. sich irgendeine ihrer vier Wurzeln überschneidet (gleich oder eine liegt
   unter der anderen), nach Normalisierung und – lokal – nach Auflösung von
   Links; die Regel unterscheidet bewusst nicht zwischen gelesener und
   geschriebener Seite, weil auch ein Item, das eine Quelle nur liest, kein
   halb geschriebenes Ziel eines anderen sehen soll,
2. eines von beiden Links folgt (`SymlinkMode::Follow`) und die Auflösung nicht
   sicher bestimmt werden kann,
3. die Obergrenze einer gemeinsamen Ressource erreicht ist:

| Ressource | Schlüssel | Obergrenze gleichzeitig |
|---|---|---|
| SSH-/SFTP-Konto | Benutzer + Host | 2 (schont `MaxSessions`, fail2ban) |
| Cloud-Konto (Google Drive, OneDrive, Dropbox, S3, WebDAV) | Konto | 2 (Ratenbegrenzung der Anbieter) |
| Gekoppeltes Gerät (Handy, Computer) | Geräte-ID | 1 |
| Lokales Laufwerk | Einhängepunkt | Anzahl der Worker |

Die Grenzen sind Konstanten, keine Einstellungen. Ein Item, das warten muss,
bleibt in Konfigurationsreihenfolge vorn und wird gestartet, sobald das
blockierende Item fertig ist; spätere, unabhängige Items dürfen vorher laufen.

## 7. Ablauf

### Stufe 1: parallel innerhalb eines Laufs

```
Koordinator (Synchronize::operator())
  arbiter_.acquire()                      unverändert, einmal je Lauf
  fällige Items bestimmen                 enabled, schedule, due, Gerätefilter
  Schleife bis alle fällig gewesenen Items fertig sind:
    starte jedes wartende Item, das mit allen laufenden zusammen laufen darf
      und für das ein Worker frei ist
    warte auf das nächste fertige Item (condition_variable)
  Ergebnisse in Konfigurationsreihenfolge zusammenführen
  bin_cleanup::run_if_due()               unverändert, nach allen Items
  arbiter_.release() (Background)
```

`SyncArbiter` bleibt unberührt: GUI und Dienst schließen sich weiterhin als
Ganzes aus. `stop()` setzt wie bisher das prozessweite Flag; alle Worker
beenden ihre Kopierschleife nach dem laufenden Block, der Koordinator wartet
auf alle und meldet erst dann „fertig“.

### Stufe 2: fortlaufender Betrieb ohne Blockade

Im fortlaufenden Betrieb wartet der Koordinator nicht mehr auf das Ende aller
Items, bevor er die nächste Runde beginnt. Bei jedem Takt startet er die
fälligen Items, die nicht selbst noch laufen und mit allen laufenden zusammen
laufen dürfen. Ein stundenlanges Backup blockiert damit nicht mehr die
minütliche Synchronisation eines anderen Ordners. Der Dienst gibt den Arbiter
frei, sobald kein Item mehr läuft; fordert die GUI den Vorrang an, werden
keine neuen Items gestartet.

Unter den fälligen Items kommt zuerst, wessen letzter Start am längsten
zurückliegt: Sonst würde ein Item, das immer fällig ist, ein anderes, das nicht
neben ihm laufen darf, für immer verdrängen. Der Koordinator geht einmal je
Sekunde um und sofort, wenn ein Item endet. Der Papierkorb wird in jeder Runde
aufgeräumt, wenn es fällig ist; er entfernt nur Einträge, die mindestens einen
Tag alt sind, und stört laufende Items nicht. Ein Stopp startet nichts mehr und
wartet auf die laufenden Items. Die GUI wartet wie bisher höchstens 60 s auf
den Dienst; ein Item des Dienstes, das länger braucht, läuft dann neben ihr.

### Stufe 3: große Übertragungen über mehrere Worker

Eine Datei wird in Abschnitten übertragen, wenn **alle** Bedingungen gelten:

1. Der Weg erlaubt es: SFTP in beide Richtungen (Lesen/Schreiben an einer
   Position), HTTP-Download mit `Range`, S3-Upload als Multipart. Nicht: lokal
   nach lokal (ein Strom lastet den Datenträger bereits aus, auf Festplatten
   schadet Parallelität), verschlüsselte Ziele (age ist ein fortlaufender
   Strom), Uploads zu Google Drive, OneDrive, Dropbox und WebDAV (fortlaufende
   Upload-Sitzungen).
2. Es lohnt sich: Datei ≥ 64 MiB **und** erwartete Restdauer ≥ 30 s, berechnet
   aus der gemessenen Rate des ersten Abschnitts.
3. Es ist ein Worker frei, und die Obergrenze des Kontos (Abschnitt 6) ist
   nicht erreicht.
4. Das Übertragungslimit ist nicht der Engpass: Wer bereits am eingestellten
   Limit überträgt, bekommt keinen weiteren Strom.

Ob mehrere Ströme über eine langsame Verbindung wirklich helfen, hängt von der
Ursache ab: Begrenzt die Bandbreite, bringen sie nichts; begrenzen Latenz und
Fenstergröße je Strom (der übliche Fall bei SFTP über das Internet), bringen
sie viel. Das wird deshalb **gemessen statt angenommen**: Die Übertragung
beginnt mit einem Strom; ein zusätzlicher Strom bleibt nur, wenn die
Gesamtrate dadurch um mindestens 20 % steigt, sonst wird er nach seinem
Abschnitt nicht verlängert.

Sicherheit der Abschnitte:

- Der Worker, dem das Item gehört, legt die Abschnittsliste an und arbeitet
  selbst mit. Helfer werden nur mit `try_submit()` geworben. Alle Beteiligten
  holen sich den nächsten freien Abschnitt über einen atomaren Index. Der
  Besitzer wartet am Ende nur auf Abschnitte, die bereits **begonnen** wurden –
  nie auf eine Aufgabe in der Warteschlange (Prinzip 5). Kommt kein Helfer,
  überträgt der Besitzer alles allein, wie heute.
- Jeder Helfer öffnet eine eigene Verbindung auf seinem Thread; keine
  Verbindung wechselt den Thread.
- Helfer zählen gegen die Obergrenze des Kontos (Abschnitt 6): Mit zwei
  Verbindungen je Konto bekommt eine Datei höchstens einen Helfer, und nur,
  solange kein zweites Item dasselbe Konto benutzt. Ein Helfer geht nach seinem
  Abschnitt, wenn ein Item auf einen Worker wartet.
- Entschieden am 21.12.2026: Auf Servern, die an Ort und Stelle beschrieben
  werden, schreiben auch die Abschnitte an Ort und Stelle, damit Besitzer,
  ACLs und Hardlinks der Zieldatei bleiben. Ein abgebrochener Upload
  hinterlässt dort wie bisher kein altes Ziel; die halbe Datei wird entfernt.
  Die Teildatei gilt weiter für Handys und für Downloads auf lokale Ziele.
- Wo eine Teildatei verwendet wird (Handys, Downloads auf lokale Ziele), wird
  erst veröffentlicht (umbenannt), wenn alle Abschnitte gemeldet haben und die
  Größe stimmt; schlägt ein Abschnitt fehl, ist die ganze Datei
  fehlgeschlagen, die Teildatei wird entfernt und das alte Ziel bleibt. Wo an
  Ort und Stelle geschrieben wird, entfernt der bisherige Weg
  (`restore_backup()`) die halbe Datei.

## 8. Anzahl der Workerthreads

Die Arbeit besteht überwiegend aus Warten auf Datenträger und Netz, nicht aus
Rechnen. Die Kernzahl ist deshalb Obergrenze und Orientierung, nicht Maß:

| Wert | Regel |
|---|---|
| Automatisch (Vorgabe) | `clamp(physische Kerne, 2, 8)` über `cpu_topology::physical_cores()` |
| Einstellbar | 2 bis Anzahl der Hardware-Threads (mindestens 2, höchstens 32) |

„Automatisch“ wird als 0 gespeichert und beim Start berechnet, damit eine auf
einen anderen Rechner kopierte Konfiguration dort passt. Ein gespeicherter Wert
über dem Maximum des Rechners wird beim Laden begrenzt. Eine Änderung wirkt mit
dem nächsten Lauf; ein laufender Pool wird nicht umgebaut.

## 9. Einstellungen und Oberfläche

`Settings` (Datei `Config`, Schlüssel `ParallelSync`, `WorkerThreads`):

```cpp
bool parallel_sync_ = false;
uint16_t worker_threads_ = 0;   // 0 = automatic
```

Einstellungsdialog, unter dem Übertragungslimit:

```
[x] Mehrere Synchronisationen gleichzeitig ausführen
    Höchstens gleichzeitig: [ Automatisch (4) ▾ ]
```

- Die Auswahl ist nur bei gesetztem Haken bedienbar. Einträge: „Automatisch
  (n)“ mit dem für diesen Rechner berechneten Wert, danach 2 … Maximum.
- Kein Wort von Threads oder Kernen in der Oberfläche.
- Vorgabe in der ersten Version: **aus**; nach einer Version Erfahrung **an**.

Fortschrittsdialog: der Balken zeigt weiterhin den Gesamtfortschritt; darunter
steht je laufendem Item eine Zeile „Item – Datei“, höchstens vier, darüber
hinaus „und n weitere“. „Abbrechen“ stoppt alle. Im Hauptfenster können mehrere
Items gleichzeitig als laufend erscheinen.

Protokoll: Zeilen verschiedener Items mischen sich. Jede Zeile eines Item-Laufs
erhält deshalb den Itemnamen als Kontext (`LogContext`, `thread_local` in
`Logging`, gesetzt vom Item-Lauf auf einem Worker; ohne gleichzeitige Läufe
bleibt das Protokoll, wie es war), damit Protokoll, E-Mail-Auszug und Assistent zuordnen können.

Rückfragen: Die Abfrage eines unbekannten Host-Schlüssels wird serialisiert –
es steht höchstens eine Frage auf dem Bildschirm; ein zweiter Worker mit
demselben Host und Schlüssel übernimmt die Antwort (`HostKeyQuestions` im
Kern, vom Programm für die Fragen der Worker benutzt; der Hauptthread fragt
direkt, weil er nicht auf ein Fenster warten kann, das er selbst zeigen
müsste). Gefragt wird bisher nur unter Windows: Der libssh-Zweig der anderen
Plattformen speichert einen unbekannten Schlüssel beim ersten Kontakt.

## 10. Tests

- `Utilities/test`: WorkerPool – alle Aufgaben laufen genau einmal, Ausnahme
  in einer Aufgabe, Zerstörung mit wartenden Aufgaben, `try_submit` bei
  ausgelastetem Pool, Stopp während des Wartens.
- Konfliktregel: Tabelle aus Pfadpaaren (gleich, verschachtelt, Geschwister,
  Links, gleiche Konten, Groß-/Kleinschreibung unter Windows und macOS).
- Integrationstests: zwei unabhängige Items laufen nachweislich gleichzeitig
  (Riegel im Test-Hook); überschneidende Items nachweislich nacheinander;
  Stopp mit mehreren laufenden Kopien; Fehler und „abandon“ in einem Item
  lassen das andere unberührt; Sicherungsnachweis und Item-Status je Item
  richtig; Vorschau in Konfigurationsreihenfolge; Übertragungslimit gilt in
  Summe; Breite 1 liefert dieselbe Reihenfolge wie bisher.
- Stufe 3: Abbruch mitten in einem Abschnitt hinterlässt das alte Ziel;
  Sitzungsabbruch eines Helfers; kein Helfer verfügbar.
- Alle vorhandenen Integrationstests laufen zusätzlich mit eingeschalteter
  Funktion und unter ThreadSanitizer (g++/clang, `-fsanitize=thread`).
- GUI-Test: Einstellung setzen, speichern, laden, Zustand danach wie vorher.

## 11. Umsetzung in Schritten

| Schritt | Inhalt | Verhalten ändert sich |
|---|---|---|
| 0 | `ItemOutcome`, Zähler je Item, Guards in den Item-Lauf, `CheckPath` je Lauf, Limit prozessweit, Protokollkontext, ThreadSanitizer-Build | nein |
| 1 | `WorkerPool`, Konfliktregel, Einstellungen und Dialog, Stufe 1, Fortschritt je Worker | nur bei gesetztem Schalter |
| 2 | Stufe 2 (fortlaufender Betrieb ohne Blockade) | nur bei gesetztem Schalter |
| 3 | Stufe 3 (Abschnitte), zuerst SFTP, dann HTTP-Download und S3 | nur bei gesetztem Schalter |

Schritt 0 ist für sich auslieferbar und beseitigt nebenbei die Annahme „nur ein
Thread synchronisiert“ aus dem Code.

## 12. Entscheidungen (21.12.2026)

1. Der Schalter ist in der ersten Version **aus**; nach einer Version Erfahrung
   wird die Vorgabe **an**.
2. Je SSH-/Cloud-Konto laufen höchstens **2** Items gleichzeitig, je Handy
   **1** – als Konstante (`parallel_sync::ITEMS_PER_ACCOUNT`,
   `ITEMS_PER_PHONE`), nicht als Einstellung.
3. Die Schwellen der Stufe 3 (64 MiB, 30 s, 20 %) werden vor der Umsetzung
   gemessen.
4. Jedes Item öffnet seinen `SshSessionScope` auf dem Thread, der es ausführt:
   eine Anmeldung je Konto, Item und Lauf. Sitzungen je Worker über den Lauf
   hinweg zu halten bleibt eine Möglichkeit, falls das zu viel wird.
5. `std::move_only_function` wird verwendet; mit g++ 15 gebaut und getestet.
   Für Homebrew-libc++ und MSVC ist der Build noch zu prüfen.

## 13. Stand der Umsetzung

| Teil | Stand |
|---|---|
| Tests zuerst: `WorkerPoolTests`, `ParallelSyncTests` (Regeln und Läufe), `TransferLimitTests` (Limit in Summe) | umgesetzt |
| `utilities.worker_pool` | umgesetzt |
| `afs_core.parallel_sync`: Workerzahl, Konfliktregel, Obergrenzen je Konto | umgesetzt |
| Einstellungen `ParallelSync`, `WorkerThreads` in `Settings`/`Config` | umgesetzt |
| Schritt 0 in `Synchronize`: Ergebnis und Gedächtnis je Item, Zähler je Item, Guards im Item-Lauf | umgesetzt |
| `CheckPath`: Prüfung außerhalb der Sperre, Grund je Thread | umgesetzt |
| Übertragungslimit prozessweit für SFTP und gekoppelte Computer | umgesetzt |
| Stufe 1: Items eines Laufs auf dem Pool, Breite 1 unverändert in Reihenfolge | umgesetzt |
| Übertragungslimit prozessweit für HTTP (Cloud, WebDAV): Dateiübertragungen zahlen in den gemeinsamen Vorrat; Anfragen ohne Datei zählen nicht | umgesetzt |
| Einstellungsdialog: Haken und Auswahl „Höchstens gleichzeitig“, Texte in sieben Sprachen, GUI-Tests | umgesetzt |
| Fortschritt je Lauf: `afs_core.sync_progress` (eine Spur je Item), Fortschrittsdialog mit einer Zeile je Worker (höchstens vier, darunter „und n weitere“), GUI-Tests | umgesetzt |
| Itemname als Kontext in jeder Protokollzeile eines gleichzeitigen Laufs (`LogContext`) | umgesetzt |
| Rückfrage zum Host-Schlüssel serialisieren (`HostKeyQuestions`); die Warteschlange ist getestet, das Zusammenspiel mit dem Meldungsfenster unter Windows nicht | umgesetzt |
| ThreadSanitizer: `WorkerPool*`, `ParallelSync*`, `SyncProgress*`, `TransferLimit*`, `SynchronizeTests`, `CheckPath*`, `Logging*`, WebDAV-Limit , `HostKeyQuestions*`, `SyncArbiter*` (101 Tests) mit clang 21 ohne Meldung gelaufen | einmalig von Hand |
| ThreadSanitizer als fester Lauf: `tools/tsanTests.sh` (clang, `build/tsan`), Standard die Tests mit Threads, `--all` die ganze Suite; in `doc/BUILD.md` beschrieben. Eine CI, die ihn von selbst startet, gibt es im Projekt nicht | umgesetzt |
| Stufe 2: fortlaufender Betrieb in Runden, Reihenfolge nach letztem Start, Dienst startet nichts Neues, solange das Programm wartet | umgesetzt |
| Stufe 3, Steuerung: `utilities.segmented_transfer` (Abschnitte, Helfer nur über `try_submit()`, Rate messen, Helfer behalten oder entlassen) | umgesetzt |
| Stufe 3, SFTP-Upload und -Download in Abschnitten (libssh: Linux, macOS), Helfer innerhalb der Kontogrenze; Upload an Ort und Stelle, auf Handys über die Teildatei | umgesetzt |
| Stufe 3, Schwellen (64 MiB, 30 s, 20 %, Abschnitt 8 MiB): Vorgaben des Konzepts, **nicht** an echten Leitungen gemessen | offen |
| Stufe 3, SFTP von Server zu Server in Abschnitten (libssh); ein Helfer nur, wenn beide Konten noch eine Verbindung tragen | umgesetzt |
| Stufe 3, Download von Cloud-Speichern (WebDAV, Google Drive, OneDrive, Dropbox, S3) in Bereichen mit `Range`; ein Server, der `Range` übergeht, bekommt die Datei wie bisher in einem Stück | umgesetzt |
| Stufe 3, S3-Upload: Multipart-Teile über mehrere Worker | umgesetzt |
| Stufe 3, libssh2-Zweig (Windows): Upload, Download und Server zu Server in Abschnitten. Hier nicht übersetzbar; der Kern (Abschnitt lesen/schreiben, Helfer-Sitzung) lief in einem Prüfprogramm gegen den Testserver, die Einbindung in die drei Kopierfunktionen ist **ungebaut und ungetestet** | umgesetzt, Windows-Build und -Test offen |
| Stufe 3, Grund eines Fehlers auf einem Helfer erreicht das Item (SFTP: Grund der Sitzung, Cloud: die Ausnahme selbst); ohne eigenen Test, ein Helfer lässt sich im Test nicht gezielt scheitern lassen | umgesetzt |
