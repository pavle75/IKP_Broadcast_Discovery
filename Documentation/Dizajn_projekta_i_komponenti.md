# Dizajn projekta i komponenti

## 1. Pregled arhitekture

Sistem omogućava klijentu da pronađe mrežnu adresu i port servisa bez
centralnog registra. Implementiran je u jeziku C++ za Windows, uz Winsock2
i UDP komunikaciju.

Klijent šalje broadcast discovery zahtjev u lokalnu mrežu. Servisne instance
koje prime zahtjev provjeravaju ime servisa; one koje odgovaraju šalju
klijentu unicast odgovor sa svojom adresom i aplikacionim portom. Više
instanci istog servisa može odgovoriti na isti zahtjev.

Trenutna implementacija koristi **broadcast**. Multicast nije implementiran.
Pronalaženje endpoint-a ne podrazumijeva da je aplikaciona komunikacija sa
pronađenim servisom dio discovery postupka.

## 2. Dijagram komponenti sistema

```mermaid
flowchart LR
    K["Klijentska strana<br/>ClientApp i DiscoveryClient"]
    S["Servisna strana<br/>ServiceApp, DiscoveryListener i ServiceInstance"]
    Z["Zajednički moduli<br/>Protocol, Networking, Common i DataStructures"]

    K -->|"DISCOVER: UDP broadcast"| S
    S -->|"DISCOVER_RESPONSE: UDP unicast"| K
    K -. "koristi" .-> Z
    S -. "koristi" .-> Z
```

**Struktura poruka i podataka na dijagramu**

Mrežne poruke su tekstualni sadržaj UDP datagrama; vrijednosti u šiljatim
zagradama predstavljaju polja koja se zamjenjuju stvarnim vrijednostima:

```text
DISCOVER|service=<ime servisa>|requestId=<identifikator>
DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

Interno, `DiscoverRequest` sadrži `service` i `requestId`, a
`DiscoverResponse` sadrži `service`, `host`, `port` i `requestId`.
Pozivi i razmjena ovih struktura između komponenti nisu zasebne mrežne
poruke. Klijentski poziv dodatno uključuje timeout i politiku izbora.

Pune strelice označavaju mrežnu razmjenu, a isprekidane korišćenje zajedničkih
modula. Dijagram prikazuje jednu servisnu instancu, ali ih može biti više.
Detalji komponenti i redoslijed razmjene prikazani su u narednim dijagramima.

## 3. Opis komponenti

### 3.1. Klijentska strana

- **ClientApp** je konzolna aplikacija koja prihvata ime servisa, politiku
  izbora i timeout. Inicijalizuje mrežne resurse i pokreće discovery postupak.
- **DiscoveryClient** formira zahtjev sa imenom servisa i identifikatorom
  zahtjeva, šalje ga i prikuplja pristigle odgovore.
- **ResponseCollector** provjerava da li odgovor pripada traženom servisu i
  tekućem zahtjevu. Duplikate endpoint-a odbacuje, a validne odgovore čuva u
  dinamičkom nizu.
- **InstanceSelector** bira prvi pristigli ili nasumično odabrani odgovor
  među prikupljenim odgovorima.

U trenutnoj konzolnoj aplikaciji odgovori se prikupljaju tokom zadatog
vremenskog prozora, a zatim se primjenjuje odabrana politika. Klijentski API
podržava i završavanje nakon prvog odgovora kada nije zatraženo prikupljanje
svih odgovora.

### 3.2. Servisna strana

- **ServiceApp** pokreće jednu servisnu instancu i upravlja njenim životnim
  ciklusom.
- **ServiceInstance** čuva ime servisa, oglašenu IPv4 adresu i aplikacioni
  port. Provjerava da li je primljeni zahtjev namijenjen toj instanci i
  formira odgovor.
- **DiscoveryListener** prima i provjerava UDP zahtjeve. Odbacuje
  neispravne, nepodudarne i duplirane zahtjeve, a na validne šalje odgovor.
  Za odgovor se može primijeniti podesivo nasumično kašnjenje — *jitter*.

Svaki listener radi u jednoj zasebnoj radnoj niti i obrađuje zahtjeve
serijski. Ne kreira se nova nit za svaki zahtjev.

### 3.3. Zajednički moduli

- **Protocol** definiše strukturu zahtjeva i odgovora te pravila
  serijalizacije, parsiranja i validacije poruka.
- **Networking** sadrži `UdpSocket`, omotač nad Winsock UDP socketom, i
  `WinsockManager`, koji upravlja inicijalizacijom i oslobađanjem Winsock
  resursa.
- **Common** sadrži zajedničke tipove i interfejs `IDatagramTransport`.
  Klijentska discovery logika koristi taj interfejs, što omogućava
  testiranje i pomoću lažnog transporta.
- **DataStructures** sadrži sopstvene implementacije `DynamicArray`,
  `HashMap` i `CircularBuffer`.

## 4. Tok discovery postupka

1. Klijent prihvata ime servisa i formira poruku `DISCOVER` sa
   identifikatorom zahtjeva.
2. Klijent šalje zahtjev UDP broadcastom na discovery port, podrazumijevano
   **9000**.
3. Servisna instanca prima datagram i provjerava format, ime servisa i to da
   li je zahtjev duplikat.
4. Odgovarajuća instanca nakon eventualnog jittera šalje unicast odgovor na
   adresu i port pošiljaoca.
5. Klijent provjerava format odgovora, ime servisa i identifikator zahtjeva
   te uklanja duplikate endpoint-a.
6. Nakon prikupljanja odgovora klijent bira instancu prema odabranoj
   politici. Ako nijedna ne odgovori u predviđenom vremenu, vraća se rezultat
   da instance nisu pronađene.

### 4.1. Sekvencijski dijagram toka podataka

```mermaid
sequenceDiagram
    participant App as ClientApp
    participant Client as DiscoveryClient
    participant ClientSocket as UdpSocket klijenta
    participant ServiceSocket as UdpSocket servisa
    participant Listener as DiscoveryListener
    participant Instance as ServiceInstance
    participant Cache as Cache duplikata
    participant Collector as ResponseCollector
    participant Selector as InstanceSelector

    App->>Client: ime servisa, politika, timeout
    Client->>Client: Formira zahtjev sa requestId
    Client->>ClientSocket: DISCOVER i broadcast odredište
    ClientSocket-->>ServiceSocket: UDP broadcast zahtjev
    ServiceSocket->>Listener: datagram i adresa pošiljaoca
    Listener->>Listener: Parsira i validira zahtjev
    alt Neispravan zahtjev
        Listener->>Listener: Odbacuje zahtjev
    else Validan zahtjev
        Listener->>Instance: Provjerava ime servisa
        Instance-->>Listener: rezultat provjere
        alt Ime ne odgovara
            Listener->>Listener: Odbacuje zahtjev
        else Ime odgovara
            Listener->>Cache: Provjerava ip:port:requestId
            Cache-->>Listener: da li je zahtjev duplikat
            alt Dupliran zahtjev
                Listener->>Listener: Odbacuje zahtjev
            else Zahtjev nije duplikat
                Listener->>Cache: Pamti ključ zahtjeva
                Listener->>Listener: Čeka podesivi jitter
                Listener->>Instance: Zahtjev za formiranje odgovora
                Instance-->>Listener: ime, opcioni host, port, requestId
                Listener->>Listener: Po potrebi određuje lokalni host
                Listener->>ServiceSocket: DISCOVER_RESPONSE i adresa klijenta
                ServiceSocket-->>ClientSocket: UDP unicast odgovor
                ClientSocket->>Client: datagram i adresa pošiljaoca
                Client->>Client: Parsira i validira odgovor
                Client->>Collector: odgovor za tekući zahtjev
                Collector->>Collector: Provjerava ime, requestId i duplikat
            end
        end
    end
    Note over Client,Collector: Mogu pristići odgovori više instanci.
    alt Prikupljen je barem jedan validan odgovor
        Client->>Selector: kolekcija odgovora i politika
        Selector-->>Client: odabrani odgovor
        Client-->>App: rezultat, broj instanci i izbor
    else Nema odgovora do isteka timeouta
        Client-->>App: nema pronađenih instanci
    end
```

**Struktura poruka i podataka na dijagramu**

```text
Zahtjev:  DISCOVER|service=<ime servisa>|requestId=<identifikator>
Odgovor:  DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

- Adresa pošiljaoca i odredišta je `Endpoint { host, port }`; ona se
  prenosi kao mrežna adresa, a nije dodatno polje tekstualnog zahtjeva.
- Ključ cache-a ima oblik `<izvorni IP>:<izvorni port>:<requestId>`.
- Rezultat klijenta je `DiscoveryResult { code, instanceCount, hasSelection,
  selected }`; polje `selected` predstavlja izabrani `DiscoverResponse`
  kada je `hasSelection` postavljen na `true`.

Prikazana je razmjena sa jednom instancom; više instanci može nezavisno
primiti isti broadcast zahtjev i odgovoriti. Slanje UDP datagrama ne
garantuje isporuku. Dijagram prikazuje uobičajen tok; greške transporta i
serijalizacije vraćaju se kao greške discovery postupka.

Primjer poruka:

```text
DISCOVER|service=WeatherService|requestId=123

DISCOVER_RESPONSE|service=WeatherService|host=127.0.0.1|port=5001|requestId=123
```

## 5. Razlozi za odabrani dizajn

1. **Nema centralnog registra.** Klijent pronalazi dostupne instance bez
   dodatne centralne komponente, ali otkrivanje zavisi od dostupnosti
   broadcast komunikacije u mreži.
2. **UDP broadcast zahtjev.** Jedan zahtjev može stići do više instanci u
   istoj broadcast mreži, bez prethodnog poznavanja njihovih adresa.
3. **Unicast odgovor.** Odgovor se šalje samo klijentu koji je pokrenuo
   discovery, umjesto svim učesnicima mreže.
4. **Odvajanje modula.** Protokol, mrežni transport i poslovna logika mogu
   se razvijati i testirati odvojeno.
5. **Transportni interfejs.** Klijentska logika se može testirati pomoću
   lažnog transporta, bez stvarne mrežne komunikacije.
6. **Timeout i validacija.** Klijent ne čeka beskonačno, a neispravne i
   nepodudarne poruke se odbacuju.
7. **Jitter.** Odlaganje odgovora smanjuje vjerovatnoću da više instanci
   odgovori u istom trenutku.
8. **Ograničeni cache duplikata.** `HashMap` omogućava provjeru već obrađenih
   zahtjeva, a `CircularBuffer` čuva redoslijed i omogućava uklanjanje
   najstarijeg unosa. Kapacitet cache-a je 256.
9. **Jedna listener nit po servisu.** Obrada je jednostavnija i kontrolisano
   gašenje je lakše. Ograničenje je serijska obrada zahtjeva: pri velikom
   naletu UDP datagrami mogu biti izgubljeni.

## 6. Kontrolisano gašenje

Pri zahtjevu za gašenje servis signalizira listener niti da završi rad.
Glavna nit sačeka njen završetak, nakon čega se zatvaraju socket i handle-ovi
i oslobađaju korišćene strukture. Time se resursi ne oslobađaju dok ih
listener još koristi.

## 7. Detaljni dizajn pojedinačnih komponenti

Dijagrami u ovom poglavlju prikazuju logičke veze, a ne nužno sve metode i
atribute klasa.

### 7.1. ClientApp i klijentski discovery

```mermaid
flowchart TD
    A["ClientApp"] -->|"ime servisa, politika, timeout"| D["DiscoveryClient"]
    A -. "inicijalizuje" .-> B["WinsockManager"]
    A -. "otvara" .-> C["UdpSocket – klijent"]
    D -->|"ime servisa i requestId"| E["Serijalizacija zahtjeva"]
    E -->|"DISCOVER i broadcast odredište"| C
    C -->|"primljeni datagram"| P["Parsiranje odgovora"]
    P -->|"validna struktura odgovora"| F["ResponseCollector"]
    F -->|"jedinstveni odgovori"| H["DynamicArray odgovora"]
    H -->|"sačuvani odgovori"| F
    F -->|"prikupljeni odgovori"| G["InstanceSelector"]
    D -->|"politika izbora"| G
    G -->|"odabrani odgovor"| D
    D -->|"rezultat, broj instanci i izbor"| A
```

**Struktura poruka i podataka na dijagramu**

```text
Zahtjev:  DISCOVER|service=<ime servisa>|requestId=<identifikator>
Odgovor:  DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

- Poziv `Discover` prima transport, ime servisa, timeout, politiku izbora i
  oznaku `collectAll`.
- Kolektor čuva objekte `DiscoverResponse { service, host, port, requestId }`;
  selektor dobija kolekciju i politiku, a vraća izabrani odgovor.
- `DiscoveryResult` sadrži `code`, `instanceCount`, `hasSelection` i
  `selected`, koji je smislen kada je izbor uspješan.

Izbor se obavlja kada se prikupljanje završi; ako nema validnih odgovora,
vraća se rezultat da instance nisu pronađene.

**ClientApp** prihvata ime servisa, politiku izbora i timeout. Kreira mrežni
socket i poziva `DiscoveryClient`.

**DiscoveryClient** formira zahtjev sa identifikatorom, šalje ga i prikuplja
odgovore. Validne odgovore predaje komponenti `ResponseCollector`, a izbor
instance komponenti `InstanceSelector`.

**ResponseCollector** čuva odgovore koji odgovaraju traženom servisu i
identifikatoru zahtjeva. Prije dodavanja provjerava da isti endpoint već nije
sačuvan.

**InstanceSelector** bira prvi prikupljeni odgovor ili nasumični odgovor iz
kolekcije.

### 7.2. ServiceApp i servisna instanca

```mermaid
flowchart TD
    A["ServiceApp"] -. "inicijalizuje" .-> B["WinsockManager"]
    A -->|"ime servisa, oglašeni host i port"| C["ServiceInstance"]
    A -->|"discovery port i raspon jittera"| D["DiscoveryListener"]
    U["UdpSocket – servis"] -->|"datagram i adresa pošiljaoca"| D
    D -->|"parsirani zahtjev"| C
    C -->|"provjera imena i podaci odgovora"| D
    D -->|"ip, izvorni port, requestId"| H["Cache duplikata"]
    H -->|"rezultat provjere"| D
    D -->|"struktura odgovora nakon jittera"| J["Serijalizacija odgovora"]
    J -->|"DISCOVER_RESPONSE"| D
    D -->|"odgovor i adresa klijenta"| U
```

**Struktura poruka i podataka na dijagramu**

```text
Zahtjev:  DISCOVER|service=<ime servisa>|requestId=<identifikator>
Odgovor:  DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

- Konfiguracija instance sadrži ime servisa, opcioni oglašeni IPv4 host i
  aplikacioni port; konfiguracija listenera uključuje discovery port i
  minimalni i maksimalni jitter.
- Primljeni `DiscoverRequest` ima polja `service` i `requestId`. Odgovor
  `DiscoverResponse` ima i `host` i `port`; ako host nije konfigurisan,
  listener ga određuje prije slanja.
- Interni ključ za provjeru duplikata je
  `<izvorni IP>:<izvorni port>:<requestId>`.

**ServiceApp** pokreće jednu servisnu instancu, započinje listener i upravlja
gašenjem.

**ServiceInstance** čuva podatke koji se oglašavaju klijentima: ime servisa,
IPv4 adresu i aplikacioni port. Odgovor formira samo kada se ime iz zahtjeva
poklapa s imenom instance.

**DiscoveryListener** prima datagrame, provjerava ih i šalje odgovore.
Listener koristi jednu radnu nit i obrađuje zahtjeve jedan po jedan.

### 7.3. Obrada servisnog zahtjeva

```mermaid
flowchart TD
    A["Prijem UDP datagrama"] -->|"sadržaj i adresa pošiljaoca"| B{"Ispravan format?"}
    B -- Ne --> X["Odbaci"]
    B -- "Da: service i requestId" --> C{"Ime servisa odgovara?"}
    C -- Ne --> X
    C -- "Da: ip, port i requestId" --> D{"Duplikat zahtjeva?"}
    D -- Da --> X
    D -- "Ne: ključ zahtjeva" --> E["Zapamti zahtjev u cache-u"]
    E -->|"validan zahtjev"| F["Sačekaj jitter"]
    F -->|"ime servisa i requestId"| G["Formiraj odgovor"]
    G -->|"host, port, ime i requestId"| H["Pošalji unicast klijentu"]
```

**Struktura poruka i podataka na dijagramu**

```text
Ulazni datagram:  DISCOVER|service=<ime servisa>|requestId=<identifikator>
Izlazni datagram: DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
Ključ duplikata:  <izvorni IP>:<izvorni port>:<requestId>
```

Izvorni IP i port dobijaju se iz mrežne adrese pošiljaoca, a ne iz polja
`host` i `port` odgovora. `requestId` u odgovoru preuzima se iz zahtjeva.

Duplikat se prepoznaje pomoću ključa sastavljenog od adrese i porta
pošiljaoca te identifikatora zahtjeva:

```text
ip:port:requestId
```

Cache je ograničen na **256 unosa**. Kada se popuni, uklanja se najstariji
unos. Dijagram je pojednostavljen: zahtjev se ne obrađuje dalje ni ako
pamćenje ključa ne uspije ili se tokom čekanja jittera zatraži gašenje.

### 7.4. Mrežna komponenta

```mermaid
flowchart TD
    A["WinsockManager"] --> B["Inicijalizacija i završetak Winsock-a"]

    D["UdpSocket"] -. implementira .-> C["IDatagramTransport"]
    E["FakeTransport – testovi"] -. implementira .-> C

    D -. "upravljanje socketom" .-> F["OpenClient / OpenService / Close"]
    D -. "metoda" .-> H["UdpSocket.SendTo"]
    D -. "metoda" .-> I["UdpSocket.ReceiveFrom"]
    P["Klijent ili listener"] -->|"datagram i odredišni endpoint"| H["UdpSocket.SendTo"]
    H -->|"UDP datagram"| M["Mreža"]
    M -->|"UDP datagram"| I["UdpSocket.ReceiveFrom"]
    I -->|"datagram i endpoint pošiljaoca"| P
```

**Struktura poruka i podataka na dijagramu**

Transport radi s nizom bajtova i njegovom dužinom, uz
`Endpoint { host, port }` kao odredište ili izvor. Sadržaj discovery
datagrama ima jedan od oblika:

```text
DISCOVER|service=<ime servisa>|requestId=<identifikator>
DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

`SendTo` prima odredište, podatke i dužinu; `ReceiveFrom` prima bafer,
njegov kapacitet, odredište za adresu pošiljaoca i timeout. Metode prenose
bajtove bez tumačenja protokolskih polja.

`DiscoveryClient` koristi transportni interfejs, dok listener koristi svoj
`UdpSocket` direktno. Prikazane strelice slanja i prijema opisuju tok kroz
stvarni socket; `FakeTransport` služi kao zamjena u klijentskim testovima.

**WinsockManager** upravlja inicijalizacijom i oslobađanjem Winsock resursa.

**UdpSocket** obavlja stvarno slanje i prijem UDP datagrama:

- klijentski socket koristi privremeni lokalni port i omogućava broadcast
  slanje;
- servisni socket se vezuje za discovery port;
- prijem koristi timeout;
- socket se zatvara nakon upotrebe.

**IDatagramTransport** omogućava da klijentska logika koristi stvarni ili
lažni transport. `FakeTransport` se koristi u testovima bez stvarne mreže.

### 7.5. Protokol

```mermaid
flowchart LR
    A["DiscoverRequest"] -->|"service, requestId"| C["Serijalizacija"]
    B["DiscoverResponse"] -->|"service, host, port, requestId"| C

    C -->|"bajtovi poruke"| D["Tekstualni UDP datagram"]
    D -->|"primljeni bajtovi"| E["Parsiranje i validacija"]

    E -->|"status Ok i parsirana polja"| F["Validna struktura"]
    E -->|"status greške"| G["Neispravna poruka"]
```

**Struktura poruka na dijagramu**

```text
DISCOVER|service=<ime servisa>|requestId=<identifikator>
DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

`DiscoverRequest` u memoriji sadrži `service` i `requestId`;
`DiscoverResponse` sadrži `service`, `host`, `port` i `requestId`.
Parsiranje vraća status `Ok`, `Malformed`, `WrongType` ili `InvalidField`;
status je interni rezultat parsiranja, ne polje mrežne poruke.

Modul **Protocol** definiše podatke i pravila razmjene:

| Poruka | Podaci |
|---|---|
| `DISCOVER` | Ime servisa i identifikator zahtjeva |
| `DISCOVER_RESPONSE` | Ime servisa, host, port i identifikator zahtjeva |

Odvajanje protokola od socketa omogućava da se ispravnost poruka testira
nezavisno od mrežne komunikacije.

### 7.6. Zajednička komponenta

```mermaid
flowchart TD
    A["Common"] -. sadrži .-> B["Endpoint"]
    A -. sadrži .-> C["IDatagramTransport"]
    A -. sadrži .-> D["Logger"]

    B -->|"odredište ili izvor datagrama"| E["IPv4 host i UDP port"]
    C -->|"podaci i endpoint pri slanju i prijemu"| F["SendTo i ReceiveFrom"]
    D -->|"formatirane poruke"| G["Informacije, upozorenja i greške"]
```

**Struktura podataka i poruka na dijagramu**

- `Endpoint { host, port }` sadrži tekstualnu IPv4 adresu i UDP port.
- Transportni interfejs razmjenjuje `Endpoint`, bafer bajtova i dužinu;
  pri prijemu se dodatno zadaje timeout.
- Logger ispisuje tekst u obliku `[INFO] <tekst>`, `[WARN] <tekst>` ili
  `[ERROR] <tekst>`. To su lokalne log poruke, ne UDP protokolske poruke.

**Common** sadrži tipove i interfejse koje koristi više modula. Time se
izbjegava njihovo dupliranje u klijentskom i servisnom dijelu.

### 7.7. Strukture podataka

```mermaid
flowchart TD
    A["ResponseCollector"] -->|"validan, jedinstven odgovor"| B["DynamicArray"]
    B -->|"sačuvani odgovori"| A

    D["DiscoveryListener"] -->|"ključ: ip, port, requestId"| E["HashMap"]
    E -->|"rezultat provjere ključa"| D
    D -->|"ključ za FIFO redoslijed"| F["CircularBuffer"]
    F -->|"najstariji ključ pri popunjenom cache-u"| D
    D -->|"uklanjanje najstarijeg ključa"| E
```

**Struktura podataka na dijagramu**

```text
Element niza odgovora: DiscoverResponse { service, host, port, requestId }
Ključ cache-a:         <izvorni IP>:<izvorni port>:<requestId>
```

Niz sadrži prikupljene odgovore. Mapa koristi ključ za provjeru prisustva,
a kružni bafer čuva iste ključeve u FIFO redoslijedu. Ovo su interne
strukture, ne zasebne mrežne poruke.

| Struktura | Namjena |
|---|---|
| **DynamicArray** | Čuva prikupljene odgovore; kapacitet se povećava po potrebi. |
| **HashMap** | Omogućava provjeru i uklanjanje ključeva već obrađenih zahtjeva. |
| **CircularBuffer** | Čuva redoslijed ključeva u ograničenom FIFO cache-u. |

`HashMap` i `CircularBuffer` zajedno čine cache duplikata: mapa služi za
provjeru prisustva, a kružni bafer za određivanje najstarijeg unosa.

### 7.8. Testna komponenta

```mermaid
flowchart TD
    A["Tests.exe"] -->|"pokreće"| B["ProtocolTests"]
    A -->|"pokreće"| C["ClientTests"]
    A -->|"pokreće"| D["Testovi struktura podataka"]
    A -->|"pokreće"| E["Servisni integracioni testovi"]
    A -->|"opciono: stress režimi"| F["Stress klijenta i ponovnog pokretanja"]

    C -->|"testni odgovori i zahtjevi"| G["FakeTransport"]
    E -->|"testni UDP zahtjevi"| H["DiscoveryListener i UDP socket"]
    H -->|"UDP odgovori"| E

    I["E2E discovery skripta"] -->|"argumenti i pokretanje"| J["ClientApp"]
    I -->|"konfiguracija i pokretanje"| K["ServiceApp"]
    J -->|"rezultati i izlazni kod"| I
    K -->|"status procesa i izlazni kod"| I

    L["stress-requests.ps1"] -->|"pokreće --stress-client"| A
    L -->|"pokreće servisne instance"| K
    N["stress-instances.ps1"] -->|"pokreće servisne instance"| K
    N -->|"UDP broadcast zahtjevi"| K
    K -->|"UDP odgovori"| N
```

**Struktura poruka i podataka na dijagramu**

U testovima koji razmjenjuju discovery poruke koriste se isti formati kao u
aplikaciji:

```text
DISCOVER|service=<ime servisa>|requestId=<identifikator>
DISCOVER_RESPONSE|service=<ime servisa>|host=<IPv4>|port=<port>|requestId=<identifikator>
```

Klijentski testovi mogu koristiti i namjerno neispravne odgovore. Parametri
testnih procesa, statusi, izlazni kodovi i CSV rezultati nisu UDP poruke.
Na primjer, klijentski stress režim prima argumente:

```text
Tests.exe --stress-client <ime> <broj zahtjeva> <timeout-ms> <first|random> <očekivani broj> <interval-ms> <csv>
```

Testovi su razdvojeni prema nivou provjere:

- **Protokolski testovi** provjeravaju format i validaciju poruka.
- **Klijentski testovi** provjeravaju obradu odgovora pomoću kontrolisanog
  lažnog transporta.
- **Testovi struktura** provjeravaju operacije nad sopstvenim strukturama
  podataka.
- **Integracioni i E2E testovi** provjeravaju povezane komponente i stvarnu
  UDP komunikaciju.
- **Stress testovi** ispituju ponovljene zahtjeve, veći broj instanci i
  ponovljeno pokretanje listenera.

Skripta `stress-requests.ps1` pokreće servisne procese i klijentski stress
režim programa `Tests.exe`. Skripta `stress-instances.ps1` zasebno pokreće
servisne procese i razmjenjuje UDP poruke s njima. Režim za ponovljeno
pokretanje listenera pokreće se preko `Tests.exe`.
