#ifndef HG_SCROLLY_TR_H
#define HG_SCROLLY_TR_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/*
 * Clean-room hash-keyed 5-language translation table (FRE/GER/ITA/SPA/TUR)
 * matching incoming English game-data strings at runtime via normalized 32-bit FNV-1a.
 */
typedef struct {
    uint32_t hash;
    const char *t[5]; /* 0=FRE, 1=GER, 2=ITA, 3=SPA, 4=TUR (i.e. L - 1) */
} HG_ScrollyTrEntry;

static inline uint32_t hg_tr_fnv1a_norm_slice(const char *s, size_t len) {
    uint32_t h = 0x811c9dc5U;
    size_t i = 0;
    while (i < len && (unsigned char)s[i] <= ' ') i++;
    while (len > i && (unsigned char)s[len - 1] <= ' ') len--;
    bool in_ws = false;
    for (; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c <= ' ') {
            if (!in_ws) {
                h ^= (uint32_t)' ';
                h *= 0x01000193U;
                in_ws = true;
            }
        } else {
            if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
            h ^= (uint32_t)c;
            h *= 0x01000193U;
            in_ws = false;
        }
    }
    return h;
}

static inline uint32_t hg_tr_fnv1a_norm(const char *s) {
    return s ? hg_tr_fnv1a_norm_slice(s, strlen(s)) : 0x811c9dc5U;
}

static const HG_ScrollyTrEntry k_scrolly_tr_table[] = {
    { 0xA3F6B78EU, { "RAPPEL AUX VISITEURS : INTERDICTION DE TIRER AU NIVEAU D'ENTREE.", "HINWEIS FUR BESUCHER : KEIN FEUERN AUF DER EINGANGSEBENE.", "SI RICORDA AI VISITATORI : VIETATO SPARARE NEL LIVELLO D'INGRESSO.", "AVISO A VISITANTES : PROHIBIDO DISPARAR EN EL NIVEL DE ENTRADA.", "ZIYARETCILERE HATIRLATMA : GIRIS KATINDA ATES ETMEK YASAKTIR." } },
    { 0x9B8A223BU, { "DANGER ANIMAUX SAUVAGES ! VOUS AVEZ 10 MINUTES....", "GEFAHR WILDE TIERE! SIE HABEN 10 MINUTEN....", "PERICOLO ANIMALI SELVATICI! AVETE 10 MINUTI....", "PELIGRO ANIMALES SALVAJES! TIENES 10 MINUTOS....", "TEHLIKE VAHSI HAYVANLAR! 10 DAKIKANIZ VAR...." } },
    { 0x47C1ACBEU, { "NOTE : INTERDICTION DE TIRER AU NIVEAU DU REACTEUR. VOUS AVEZ 16 MINUTES....", "HINWEIS : KEIN FEUERN AUF DER REAKTOREBENE. SIE HABEN 16 MINUTEN....", "NOTA : VIETATO SPARARE SUL LIVELLO DEL REATTORE. AVETE 16 MINUTI....", "NOTA : PROHIBIDO DISPARAR EN EL NIVEL DEL REACTOR. TIENES 16 MINUTOS....", "NOT : REAKTOR KATINDA ATES ETMEK YASAKTIR. 16 DAKIKANIZ VAR...." } },
    { 0x64418440U, { "VOUS AVEZ 16 MINUTES....", "SIE HABEN 16 MINUTEN....", "AVETE 16 MINUTI....", "TIENES 16 MINUTOS....", "16 DAKIKANIZ VAR...." } },
    { 0xF6B81217U, { "DE L'EAU, DES GAUFRES ET DES MORGS....", "WASSER, WAFFELN UND MORGS....", "ACQUA, WAFER E MORG....", "AGUA, OBLEAS Y MORGS....", "SU, GOFRETLER VE MORGLAR...." } },
    { 0xCD77117EU, { "LE JARDIN DE JARRYS !", "DER GARTEN VON JARRYS!", "IL GIARDINO DI JARRYS!", "EL JARDIN DE JARRYS!", "JARRYS BAHCESI!" } },
    { 0xF5B1FCD8U, { "DES LEMMINGS ME TOMBENT SUR LA TETE.... J'OUVRE LE FEU ET ILS FINISSENT EN CHARPIE....", "LEMMINGE FALLEN MIR AUF DEN KOPF.... ICH EROFFNE DAS FEUER UND SIE WERDEN ZERFETZT....", "I LEMMING MI CADONO IN TESTA.... APRO IL FUOCO E FINISCONO A PEZZI....", "LOS LEMMINGS CAEN SOBRE MI CABEZA.... ABRO FUEGO Y ACABAN TRITURADOS....", "BASIMA SUREKLI LEMMING DUSUYOR.... ATES ACIYORUM VE PARAMPARCA OLUYORLAR...." } },
    { 0xC257263EU, { "VOUS AVEZ 16 MINUTES POUR LANCER LES GENERATEURS ET VOUS ECHAPPER.", "SIE HABEN 16 MINUTEN, UM DIE GENERATOREN ZU STARTEN UND ZU ENTKOMMEN.", "AVETE 16 MINUTI PER AVVIARE I GENERATORI E FUGGIRE.", "TIENES 16 MINUTOS PARA ENCENDER LOS GENERADORES Y ESCAPAR.", "JENERATORLERI CALISTIRIP KACMAK ICIN 16 DAKIKANIZ VAR." } },
    { 0xD6485482U, { "L'ASILE.... VOUS AVEZ 10 MINUTES POUR ATTEINDRE LA SECURITE !!", "DIE ANSTALT.... SIE HABEN 10 MINUTEN BIS ZUR SICHERHEIT !!", "IL MANICOMIO.... AVETE 10 MINUTI PER METTERVI IN SALVO !!", "EL MANICOMIO.... TIENES 10 MINUTOS PARA PONERTE A SALVO !!", "AKIL HASTANESI.... GUVENLI BOLGEYE ULASMAK ICIN 10 DAKIKANIZ VAR !!" } },
    { 0xDA59094AU, { "LE FROMAGE EST PLUS UTILE QUE VOUS NE LE PENSEZ !", "KASE IST NUTZLICHER ALS MAN DENKT!", "IL FORMAGGIO E PIU UTILE DI QUANTO PENSI!", "EL QUESO ES MAS UTIL DE LO QUE PIENSAS!", "PEYNIR DUSUNDUGUNUZDEN COK DAHA FAYDALIDIR!" } },
    { 0x3D0B4947U, { "N'OUBLIEZ PAS : COURTES RAFALES CONTROLEES.", "DENKT DARAN : KONTROLLIERTE KURZE FEUERSTOSSE.", "RICORDATE : RAFFICHE BREVI E CONTROLLATE.", "RECUERDA : RAFAGAS CORTAS Y CONTROLADAS.", "UNUTMAYIN : KONTROLLU VE SERI ATISLAR YAPIN." } },
    { 0x47E3446BU, { "3 MINUTES ET LE COMPTE A REBOURS TOURNE....", "NOCH 3 MINUTEN UND DER COUNTDOWN LAUFT....", "3 MINUTI E IL CONTO ALLA ROVESCIA SCORRE....", "3 MINUTOS Y CONTANDO....", "3 DAKIKA KALDI VE SURE ISLIYOR...." } },
    { 0x5B3BD45EU, { "BIENVENUE A L'AGENCE DE DATATION AU CARBONE DE BUCKMINSTER PARK....", "WILLKOMMEN BEI DER KARBONDATIERUNGS-AGENTUR IM BUCKMINSTER PARK....", "BENVENUTI ALL'AGENZIA DI DATAZIONE AL CARBONIO DI BUCKMINSTER PARK....", "BIENVENIDO A LA AGENCIA DE DATACION POR CARBONO DE BUCKMINSTER PARK....", "BUCKMINSTER PARKI KARBON YAS TAYINI AJANSINA HOS GELDINIZ...." } },
    { 0x1F7380F7U, { "CENTRE DE LOISIRS. ENVAHI DEPUIS PAR LA FAUNE SAUVAGE.", "FREIZEITZENTRUM. INZWISCHEN VON WILDTIEREN UBERFALLEN.", "CENTRO RICREATIVO. ORA INVASO DALLA FAUNA SELVATICA.", "CENTRO DE OCIO. AHORA INVADIDO POR ANIMALES SALVAJES.", "EGLENCE MERKEZI. VAHSI YASAM TARAFINDAN ISTILA EDILMIS." } },
    { 0x941D1815U, { "LA SALLE DES SQUELETTES....", "DIE SKELETTHALLE....", "LA SALA DEGLI SCHELETRI....", "LA SALA DE LOS ESQUELETOS....", "ISKELET SALONU...." } },
    { 0xBD7D6912U, { "LE DTS INDIQUE \"CENTRE DE DEVELOPPEMENT URBAIN\". C'ESTPLUTOT UN CAUCHEMAR.", "LAUT DTS IST DAS EIN \"STADTENTWICKLUNGSZENTRUM\". FUR MICH SIEHT ES WIE EIN ALPTRAUM AUS.", "IL DTS DICE CHE QUESTO E UN \"CENTRO DI SVILUPPO URBANO\". A ME SEMBRA UN INCUBO.", "EL DTS DICE QUE ESTO ES UN \"CENTRO DE DESARROLLO URBANO\". A MI ME PARECE UNA PESADILLA.", "DTS BURANIN BIR \"KENTSEL GELISIM MERKEZI\" OLDUGUNU SOYLUYOR. NE KADAR ESKI BILMIYORUM AMA BANA KABUS GIBI GORUNUYOR." } },
    { 0x77A84B4EU, { "BIENVENUE AU CENTRE COMMERCIAL DE GRAVEYARD. SI VOUS NE LE VOYEZ PAS, C'EST EN RUPTURE DE STOCK.", "WILLKOMMEN IM GRAVEYARD-EINKAUFSZENTRUM. WAS SIE HIER NICHT SEHEN, IST AUSVERKAUFT.", "BENVENUTI AL CENTRO COMMERCIALE DI GRAVEYARD. SE NON LO VEDETE QUI, E ESAURITO.", "BIENVENIDO AL CENTRO COMERCIAL GRAVEYARD. SI NO LO VES AQUI, ESTA AGOTADO.", "GRAVEYARD ALISVERIS MERKEZINE HOS GELDINIZ. BURADA GOREMIYORSANIZ STOKTA KALMAMISTIR." } },
    { 0x0572CDA1U, { "PARC TRIASIQUE....", "TRIASSIC-PARK....", "PARCO TRIASSICO....", "PARQUE TRIASICO....", "TRIYAS PARKI...." } },
    { 0x40F1E6AFU, { "BIENVENUE DANS LA ZONE D'ENTRAINEMENT 1....", "WILLKOMMEN IN DER TRAININGSZONE 1....", "BENVENUTI NELLA ZONA D'ADDESTRAMENTO 1....", "BIENVENIDO A LA ZONA DE ENTRENAMIENTO 1....", "EGITIM BOLGESI 1'E HOS GELDINIZ...." } },
    { 0xB33807CAU, { "BIENVENUE DANS LA ZONE D'ENTRAINEMENT 2....", "WILLKOMMEN IN DER TRAININGSZONE 2....", "BENVENUTI NELLA ZONA D'ADDESTRAMENTO 2....", "BIENVENIDO A LA ZONA DE ENTRENAMIENTO 2....", "EGITIM BOLGESI 2'YE HOS GELDINIZ...." } },
    { 0xC9D11455U, { "BIENVENUE DANS LA ZONE D'ENTRAINEMENT 3....", "WILLKOMMEN IN DER TRAININGSZONE 3....", "BENVENUTI NELLA ZONA D'ADDESTRAMENTO 3....", "BIENVENIDO A LA ZONA DE ENTRENAMIENTO 3....", "EGITIM BOLGESI 3'E HOS GELDINIZ...." } },
    { 0x769A1AF8U, { "BIENVENUE DANS LA ZONE D'ENTRAINEMENT 4....", "WILLKOMMEN IN DER TRAININGSZONE 4....", "BENVENUTI NELLA ZONA D'ADDESTRAMENTO 4....", "BIENVENIDO A LA ZONA DE ENTRENAMIENTO 4....", "EGITIM BOLGESI 4'E HOS GELDINIZ...." } },
    { 0x757C3F43U, { "BIENVENUE DANS LA ZONE D'ENTRAINEMENT 5....", "WILLKOMMEN IN DER TRAININGSZONE 5....", "BENVENUTI NELLA ZONA D'ADDESTRAMENTO 5....", "BIENVENIDO A LA ZONA DE ENTRENAMIENTO 5....", "EGITIM BOLGESI 5'E HOS GELDINIZ...." } },
    { 0xDF6062A0U, { "ASCENSEUR ACTIVE.", "AUFZUG AKTIVIERT.", "ASCENSORE ATTIVATO.", "ASCENSOR ACTIVADO.", "ASANSOR CALISTIRILDI." } },
    { 0xFCD7D615U, { "PORTE COMMANDEE A DISTANCE PAR INTERRUPTEUR.", "TUR WIRD FERNGESTEUERT PER SCHALTER BETATIGT.", "PORTA CONTROLLATA A DISTANZA DA UN INTERRUTTORE.", "PUERTA CONTROLADA REMOTAMENTE POR INTERRUPTOR.", "KAPI UZAKTAN ANAHTARLA KONTROL EDILIYOR." } },
    { 0x1F13D833U, { "VERROU DE SECURITE DESACTIVE AVEC LA CARTE !", "SICHERHEITSSCHLOSS MIT SCHLUSSELKARTE ENTRIEGELT!", "BLOCCO DI SICUREZZA DISATTIVATO CON SCHEDA!", "CIERRE DE SEGURIDAD DESACTIVADO CON TARJETA!", "GUVENLIK KILIDI KARTLA ACILDI!" } },
    { 0x0C0610BEU, { "CLOISON DE SECURITE VERROUILLEE - CLE REQUISE.", "SICHERHEITSTUR VERSCHLOSSEN - SCHLUSSEL ERFORDERLICH.", "PARATIA DI SICUREZZA BLOCCATA - CHIAVE RICHIESTA.", "COMPUERTA DE SEGURIDAD CERRADA - REQUIERE LLAVE.", "GUVENLIK KAPISI KILITLI - ANAHTAR GEREKLI." } },
    { 0x2B897F5FU, { "INVENTAIRE PLEIN !", "INVENTAR VOLL!", "INVENTARIO PIENO!", "INVENTARIO LLENO!", "ENVANTER DOLU!" } },
    { 0xA5705A01U, { "PAS DE PLACE AU SOL POUR POSER L'OBJET.", "KEIN PLATZ AM BODEN ZUM ABLEGEN.", "NESSUNO SPAZIO A TERRA PER LASCIARE L'OGGETTO.", "NO HAY ESPACIO EN EL SUELO PARA SOLTAR EL OBJETO.", "YERE ESYA BIRAKMAK ICIN YER YOK." } },
    { 0xFEED607AU, { "MISSION ACCOMPLIE ! RETOUR A LA CARTE DE GRAVEYARD.", "MISSION ERFULLT! ZURUCK ZUR GRAVEYARD-WELTKARTE.", "MISSIONE COMPIUTA! RITORNO ALLA MAPPA DI GRAVEYARD.", "MISION CUMPLIDA! VOLVIENDO AL MAPA DE GRAVEYARD.", "GOREV TAMAMLANDI! GRAVEYARD DUNYA HARITASINA DONULUYOR." } },
    { 0x0BF0B26EU, { "Oups", "Hoppla", "Ops", "Uy", "Hay aksi" } },
    { 0xF6DD2791U, { "Hmm. Il doit y avoir quelque chose d'utile la-derriere.", "Hmm. Dahinter muss etwas Nutzliches sein.", "Hmm. Deve esserci qualcosa di utile li dietro.", "Hmm. Debe haber algo util detras de eso.", "Hmm. Bunun arkasinda ise yarar bir sey olmali." } },
    { 0xC0D45A70U, { "Je me demande ce qu'il y a par la...", "Ich frage mich, was da druben ist...", "Mi chiedo cosa ci sia la dentro...", "Me pregunto que habra por ahi...", "Orada ne oldugunu merak ediyorum..." } },
    { 0x5292754CU, { "Mmmm. Des grenades", "Mmmm. Granaten", "Mmmm. Granate", "Mmmm. Granadas", "Mmmm. El bombalari" } },
    { 0xB8525B25U, { "He, ce n'etait pas la la derniere fois que j'ai regarde.", "Hey, das war vorhin noch nicht da.", "Ehi, non c'era l'ultima volta che ho guardato.", "Oye, eso no estaba ahi la ultima vez que mire.", "Hey, son baktigimda bu burada degildi." } },
    { 0x5A9F70AAU, { "Quel etait ce bruit ?", "Was war das fur ein Gerausch?", "Che cos'era quel rumore?", "Que fue ese ruido?", "O gurultu de neydi?" } },
    { 0x85E4ABF1U, { "Quelque chose vient de s'enclencher.", "Irgendetwas ist gerade eingerastet.", "Qualcosa e appena scattato in posizione.", "Algo acaba de encajar en su sitio.", "Bir sey yerine oturdu." } },
    { 0x32DA96C7U, { "Attention ou vous marchez.", "Pass auf, wo du hintrittst.", "Attento a dove metti i piedi.", "Cuidado donde pisas.", "Adimina dikkat et." } },
    { 0xB7880638U, { "Ce sera utile pour les rencontres rapprochees.", "Das wird im Nahkampf nutzlich sein.", "Tornera utile negli scontri ravvicinati.", "Esto vendra bien en encuentros cercanos.", "Yakin catismalarda bu cok ise yarayacak." } },
    { 0x317D5588U, { "Exactement ce qu'il nous fallait.", "Genau das, was wir gebraucht haben.", "Proprio quello che ci voleva.", "Justo lo que receto el doctor.", "Tam da ihtiyacimiz olan sey." } },
    { 0x08BFC7EBU, { "Cela doit appeler un ascenseur du niveau inferieur.", "Das ruft wohl einen Aufzug von unten.", "Questo deve chiamare un ascensore dal piano inferiore.", "Esto debe llamar a un ascensor del piso inferior.", "Bu dugme alt kattan bir asansor cagiriyor olmali." } },
    { 0x06760D8EU, { "Hmm. Il doit y avoir un ascenseur ailleurs a ce niveau.", "Hmm. Auf dieser Ebene muss es noch einen Aufzug geben.", "Hmm. Deve esserci un ascensore altrove su questo piano.", "Hmm. Debe haber un ascensor en otra parte de este nivel.", "Hmm. Bu katta baska bir yerde asansor olmali." } },
    { 0xB558FA7FU, { "Attention, on dirait qu'on est encercles.", "Passt auf, es klingt als waren wir umzingelt.", "Attenti, sembra che siamo circondati.", "Tened cuidado, parece que estamos rodeados.", "Dikkatli olun, etrafimiz sarilmis gibi gorunuyor." } },
    { 0xC7261D2CU, { "On dirait une petite cache d'armes.", "Das sieht wie ein kleines Waffenlager aus.", "Sembra un piccolo deposito di armi.", "Esto parece un pequeno escondite de armas.", "Burasi kucuk bir silah deposuna benziyor." } },
    { 0x3AF5BB05U, { "Ouah ! Il y a assez de puissance de feu ici pour nous envoyer en orbite !", "Wow! Hier gibt es genug Feuerkraft, um uns in den Orbit zu jagen!", "Wow! C'e abbastanza potenza di fuoco qui per spedirci in orbita!", "Vaya! Hay suficiente potencia de fuego aqui para mandarnos a orbita!", "Vay canina! Burada bizi yorungeye ucuracak kadar cephane var!" } },
    { 0xED0A166DU, { "A seulement quatre pas de la sortie !", "Nur noch vier Schritte bis zum Ausgang!", "A soli quattro passi dall'uscita!", "A solo cuatro pasos de la salida!", "Cikisa sadece dort adim kaldi!" } },
    { 0x945A7DC2U, { "C'est peut-etre exactement ce qu'on cherche !", "Das konnte genau das sein, wonach wir suchen!", "Potrebbe essere proprio cio che stiamo cercando!", "Esto podria ser justo lo que buscamos!", "Tam da aradigimiz sey bu olabilir!" } },
    { 0xF63B3E57U, { "Pouah, ca sent le piege...", "Puh, hier stimmt etwas nicht...", "Uhm, sento puzza di bruciato...", "Uf, aqui huele a trampa...", "Burada bir bit yenigi var..." } },
    { 0xB7845C54U, { "Les panneaux ne plaisantaient pas. Ca sent vraiment les egouts !", "Die Schilder haben nicht gescherzt. Es stinkt wie in der Kanalisation!", "Quei cartelli non scherzavano. Puzza davvero come una fogna!", "Esos carteles no bromeaban. Definitivamente huele a cloaca!", "Tabelalar saka yapmiyormus. Burasi resmen lahim gibi kokuyor!" } },
    { 0x3C5E592DU, { "Voila l'interrupteur qu'on cherchait...", "Das ist der Schalter, den wir gesucht haben...", "Ecco l'interruttore che stavamo cercando...", "Ese es el interruptor que buscabamos...", "Aradigimiz anahtar iste bu..." } },
    { 0x681D6832U, { "Ce doit etre le panneau de controle principal de cet ascenseur.", "Das muss das Hauptbedienfeld fur diesen Aufzug sein.", "Questo dev'essere il pannello di controllo principale dell'ascensore.", "Este debe ser el panel de control principal de este ascensor.", "Bu asansorun ana kontrol paneli bu olmali." } },
    { 0xB282C383U, { "Je pense que c'est le panneau de controle de l'ascenseur.", "Ich glaube, das ist die Aufzugssteuerung.", "Penso che questo sia il comando dell'ascensore.", "Creo que este es el panel de control del ascensor.", "Sanirim bu asansor kontrol paneli." } },
    { 0x7F4166C3U, { "Enfin de l'air frais !", "Endlich frische Luft!", "Finalmente aria fresca!", "Aire fresco por fin!", "Nihayet temiz hava!" } },
    { 0xCAAB6D60U, { "J'ai cru que j'allais vomir !", "Ich dachte schon, ich muss mich ubergeben!", "Pensavo che avrei vomitato!", "Crei que iba a vomitar!", "Neredeyse kusacagimi sandim!" } },
    { 0xD1EE872DU, { "Je deteste le poisson !", "Ich hasse Fisch!", "Odio il pesce!", "Odio el pescado!", "Baliktan nefret ederim!" } },
    { 0x6E784F83U, { "Quel beau gosse", "Was fur ein gutaussehender Kerl", "Che bel tipo", "Que tipo tan apuesto", "Ne yakisikli bir adam" } },
    { 0xAFC0B916U, { "La question est : qu'y a-t-il la-dedans ?", "Die Frage ist: Was ist da drin?", "La domanda e: cosa c'e li dentro?", "La pregunta es: que hay ahi dentro?", "Asil soru su, iceride ne var?" } },
    { 0x44299A2CU, { "Aaaah ! Des petites betes poilues !!", "Iiiih! Kleine pelzige Dinger!!", "Aaaah! Piccoli esseri pelosi!!", "Aaaah! Pequenas cosas peludas!!", "Iyyy! Kucuk tuylu yaratiklar!!" } },
    { 0xC03C132FU, { "mmmmm... rouge, tres seyant.", "mmmmm... rot, sehr schick.", "mmmmm... rosso, molto elegante.", "mmmmm... rojo, muy atractivo.", "mmmmm... kirmizi, cok sik." } },
    { 0x033E6CB7U, { "Un ascenseur, tres interessant.", "Ein Aufzug, sehr interessant.", "Un ascensore, molto interessante.", "Un ascensor, muy interesante.", "Bir asansor, cok ilginc." } },
    { 0xC215C82BU, { "Oh-oh !", "Oh-oh!", "Oh-oh!", "Oh-oh!", "Eyvah!" } },
    { 0x87D7BC32U, { "Quel bel endroit... J'ai trrreees sommeil....", "Was fur ein schoner Ort... Ich bin soooo mude....", "Che bel posto... Mi sento mooolto assonnato....", "Que lugar tan agradable... Tengo muuucho sueno....", "Ne guzel bir yer... Cok uykum geldi...." } },
    { 0x684D9CE4U, { "Cet endroit a du etre bati par les Dieux !!", "Dieser Ort muss von den Gottern erbaut worden sein!!", "Questo posto dev'essere stato costruito dagli Dei!!", "Este lugar debe haber sido construido por los Dioses!!", "Burasi Tanrilar tarafindan insa edilmis olmali!!" } },
    { 0x8A3AD9D0U, { "Superbe, quelle vue !", "Cool, was fur eine Aussicht!", "Fantastico, che vista!", "Genial, que vista!", "Harika, ne manzara ama!" } },
    { 0x5DB36C50U, { "Une belle bordure herbacee irait bien la-bas.", "Ein schones Staudenbeet wurde dort gut hinpassen.", "Ci starebbe bene una bella aiuola laggiu.", "Vendria bien un bonito borde herbaceo por alli.", "Suraya guzel bir cicek tarhisi iyi giderdi." } },
    { 0xB5AFAFCFU, { "Quelques noix seraient bienvenues.", "Ein paar Nusse waren jetzt gut.", "Ci vorrebbero delle noci.", "Nos vendrian bien unas nueces.", "Biraz findik fistik olsaydi iyi olurdu." } },
    { 0xD355CBA7U, { "Oh le gentil petit ecureuil.", "Na so ein braves Eichhornchen.", "Oh che bel scoiattolino.", "Que ardilla tan simpatica.", "Sevimli kucuk sincap." } },
    { 0xA85A0640U, { "Un ecureuil roux... plutot rare par ici.", "Ein rotes Eichhornchen... ziemlich selten hier.", "Uno scoiattolo rosso... piuttosto raro da queste parti.", "Una ardilla roja... bastante rara por estas tierras.", "Kizil bir sincap... buralarda oldukca nadirdir." } },
    { 0x576A0BFAU, { "La sortie... ou ca ?", "Der Ausgang... wo?", "L'uscita... dove?", "La salida... donde?", "Cikis... nerede?" } },
    { 0xF15A2010U, { "Allez, on y va !", "Alles klar, los geht's!", "Bene, andiamo!", "Muy bien, vamos!", "Pekala, hadi gidelim!" } },
    { 0xAADA901BU, { "La sortie est par ici.", "Der Ausgang ist hier entlang.", "L'uscita e da questa parte.", "La salida es por aqui.", "Cikis bu tarafta." } },
    { 0x514C81B7U, { "Enfin un moyen de sortir de ce labyrinthe !", "Endlich ein Ausweg aus diesem Labyrinth!", "Finalmente una via d'uscita da questo labirinto!", "Por fin, una salida de este laberinto!", "Nihayet bu labirentten bir cikis yolu!" } },
    { 0xEB90B52CU, { "J'ai un mauvais pressentiment !", "Ich habe ein ganz mieses Gefuhl dabei!", "Ho un brutto presentimento!", "Tengo un mal presentimiento sobre esto!", "Icimde bununla ilgili kotu bir his var!" } },
    { 0x02CDB8E3U, { "Attendez, je viens de voir un eclair rouge !!!!!", "Moment mal, ich habe gerade etwas Rotes aufblitzen sehen!!!!!", "Aspetta un attimo, ho appena visto un lampo rosso!!!!!", "Espera un minuto, acabo de ver un destello rojo!!!!!", "Bir dakika, az once kirmizi bir parilti gordum!!!!!" } },
    { 0xC80CFBE1U, { "Attention, je crois qu'on a de la visite.", "Vorsicht, ich glaube wir haben Gesellschaft.", "Attenti, credo che abbiamo compagnia.", "Cuidado, creo que tenemos compania.", "Adiminiza dikkat edin, sanirim misafirimiz var." } },
    { 0x837B881EU, { "Ce jardin cache plus de choses qu'il n'y parait.", "In diesem Garten steckt mehr, als man auf den ersten Blick sieht.", "Penso che questo giardino nasconda piu di quanto sembri.", "Creo que en este jardin hay mas de lo que parece.", "Bence bu bahcede gorunenden cok daha fazlasi var." } },
    { 0x90DB4BDBU, { "Je me demande ce qui se passe si j'appuie sur ce bouton...", "Mal sehen, was passiert, wenn ich diesen Knopf drucke...", "Mi chiedo cosa succeda se premo questo pulsante...", "Me pregunto que pasara si pulso este boton...", "Bu dugmeye basinca ne olacagini merak ediyorum..." } },
    { 0x0360D891U, { "Je crois que je viens de marcher dans quelque chose...", "Ich glaube, ich bin gerade in etwas hineingetreten...", "Credo di aver appena calpestato qualcosa...", "Creo que acabo de pisar algo...", "Sanirim az once bir seye bastim..." } },
    { 0x03582F5DU, { "On dirait l'une des salles des generateurs !", "Das sieht wie einer der Generatorraume aus!", "Quella sembra una delle sale generatori!", "Esa parece una de las salas de generadores!", "Burasi jenerator odalarindan birine benziyor!" } },
    { 0xE7D5A392U, { "J'ai atteint la salle du generateur !", "Ich habe den Generatorraum erreicht!", "Ho raggiunto la sala del generatore!", "He llegado a la sala del generador!", "Jenerator odasina ulastim!" } },
    { 0xDD048C65U, { "J'ai le tournis !", "Mir wird schwindelig!", "Mi gira la testa!", "Me estoy mareando!", "Basim donmeye basladi!" } },
    { 0xF2FE6946U, { "Qui a eteint la lumiere ?", "Wer hat das Licht ausgeschaltet?", "Chi ha spento le luci?", "Quien apago las luces?", "Isiklari kim kapatti?" } },
    { 0xE55C7335U, { "Cela devrait servir plus tard...", "Die sollten spater noch nutzlich sein...", "Questi torneranno utili piu avanti...", "Esto deberia ser util mas adelante...", "Bunlar daha sonra isimize yarayacak..." } },
    { 0x267B4F85U, { "Mouaaahahahahah.", "Muaaaahahahahah.", "Muaaaahahahahah.", "Muaaaahahahahah.", "Muaaaahahahahah." } },
    { 0x8EAE3FB5U, { "D'ou sortent tous ces cadavres ?", "Woher kommen all diese Leichen?", "Da dove saltano fuori tutti questi cadaveri?", "De donde salieron todos estos cuerpos?", "Tum bu cesetler nereden cikti?" } },
    { 0x3A5EC3CCU, { "Il y a plein de cadavres dans le coin...", "Hier liegen jede Menge tote Dinger herum...", "Ci sono parecchi cadaveri qui intorno...", "Hay muchas cosas muertas por aqui...", "Etrafta bir suru olu sey var..." } },
    { 0x73EFB788U, { "Ca ne me dit rien qui vaille.", "Das gefallt mir gar nicht.", "Non mi piace per niente.", "No me gusta como se ve esto.", "Bunun gorunusu hic hosuma gitmedi." } },
    { 0x10230C0DU, { "Quelque chose bouge en bas...", "Da unten bewegt sich etwas...", "C'e qualcosa che si muove di sotto...", "Hay algo moviendose abajo...", "Alt katta hareket eden bir seyler var..." } },
    { 0x88AB24C3U, { "Ne suis-je pas deja passe ici ?", "War ich nicht schon einmal hier?", "Non sono gia stato qui?", "No he estado aqui antes?", "Daha once buraya gelmemis miydim?" } },
    { 0xB5D509BEU, { "Je viens d'avoir une etrange impression de deja-vu...", "Ich hatte gerade ein seltsames Deja-vu-Gefuhl...", "Ho appena avuto una strana sensazione di deja-vu...", "Acabo de tener una curiosa sensacion de deja vu...", "Az once tuhaf bir dejavu hissine kapildim..." } },
    { 0x6EE6B0F9U, { "Attendez. Quelque chose a change dans cette salle.", "Moment mal. Etwas ist anders an diesem Raum.", "Aspetta. C'e qualcosa di diverso in questa stanza.", "Espera. Hay algo diferente en esta sala.", "Bir dakika. Bu odada farkli bir sey var." } },
    { 0x7EB7F6C5U, { "Quelque chose d'etrange se passe ici...", "Hier geht etwas Seltsames vor sich...", "Qui sta succedendo qualcosa di strano...", "Algo extrano esta pasando aqui...", "Burada tuhaf bir seyler donuyor..." } },
    { 0x9C4D291BU, { "Il y a vraiment quelque chose qui bouge derriere cette porte !", "Hinter dieser Tur bewegt sich definitiv etwas!", "C'e sicuramente qualcosa che si muove dietro questa porta!", "Definitivamente hay algo moviendose detras de esta puerta!", "Bu kapinin arkasinda kesinlikle hareket eden bir sey var!" } },
    { 0x7C6ACF1EU, { "J'entends des pas de l'autre cote de ce mur !", "Ich hore Schritte auf der anderen Seite dieser Wand!", "Sento dei passi dall'altra parte di questo muro!", "Oigo pasos al otro lado de esta pared!", "Bu duvarin diger tarafindan ayak sesleri duyabiliyorum!" } },
    { 0xA2A538A3U, { "J'ai la cle de sortie !", "Ich habe den Ausgangsschlussel!", "Ho la chiave d'uscita!", "Tengo la llave de salida!", "Cikis anahtarini aldim!" } },
    { 0x0013ADE8U, { "Ah. C'est la cle de sortie !", "Ah. Das ist der Ausgangsschlussel!", "Ah. Ecco la chiave d'uscita!", "Ah. Esa es la llave de salida!", "Ah. Iste bu cikis anahtari!" } },
    { 0xD0CA623AU, { "mmmmmm... du fromage", "mmmmmm... Kase", "mmmmmm... formaggio", "mmmmmm... queso", "mmmmmm... peynir" } },
    { 0x047A1A24U, { "Encore une chasse aux insectes ?", "Wird das wieder eine Kaferjagd?", "Sara un'altra caccia agli insetti?", "Va a ser otra cacería de bichos?", "Bu da baska bir bocek avina mi donusecek?" } },
    { 0xA38821BEU, { "Des Rahls !!!", "Rahls!!!", "Rahl!!!", "Rahls!!!", "Rahl'lar!!!" } },
    { 0x516F3719U, { "Encore des Rahls !!!!!", "Noch mehr Rahls!!!!!", "Altri Rahl!!!!!", "Mas Rahls!!!!!", "Daha fazla Rahl!!!!!" } },
    { 0xDF3A49F7U, { "Il faut encore trouver la sortie !", "Wir mussen noch den Ausgang finden!", "Dobbiamo ancora trovare l'uscita!", "Aun hay que encontrar la salida!", "Hala cikisi bulmamiz gerekiyor!" } },
    { 0x898FA858U, { "Juste quand vous pensiez pouvoir verifier votre inventaire !", "Gerade als man dachte, man konne sicher sein Inventar prufen!", "Proprio quando pensavi fosse sicuro controllare l'inventario!", "Justo cuando pensabas que era seguro mirar tu inventario!", "Tam da envanteri kontrol etmenin guvenli oldugunu dusundugun anda!" } },
    { 0x0823B134U, { "Ca ne me dit rien qui vaille...", "Das sieht gar nicht gut aus...", "Non mi piace l'aspetto di tutto questo...", "No me gusta como pinta esto...", "Bunun gorunusu hic hosuma gitmedi..." } },
    { 0x9A07D948U, { "...ni de ca...", "...oder das hier...", "...o questo...", "...o esto...", "...ya da bu..." } },
    { 0x78DA13B3U, { "Qu'est-ce que ca veut dire ?", "Was bedeutet das?", "Che cosa significa?", "Que significa eso?", "Bu ne anlama geliyor?" } },
    { 0x8067275AU, { "Je ne dois pas perdre ma concentration une seule seconde !", "Ich darf keine Sekunde lang die Konzentration verlieren!", "Non posso perdere la concentrazione nemmeno per un secondo!", "No puedo perder la concentracion ni un segundo!", "Bir saniye bile dikkatimi dagitmamaliyim!" } },
    { 0x0FF66A27U, { "....ni de ca !!", "....oder das da!!", "....o quello!!", "....o aquello!!", "....ya da su!!" } },
    { 0x7D390A54U, { "Vous qui entrez ici, abandonnez tout espoir !", "Lasst alle Hoffnung fahren, die ihr hier eintretet!", "Lasciate ogni speranza o voi ch'entrate!", "Abandonad toda esperanza los que entrais aqui!", "Buraya girenler, tum umudunuzu geride birakin!" } },
    { 0x4CA61544U, { "Oh ! Alors vous en voulez !!!", "Oh! Ihr wollt also etwas hiervon!!!", "Oh! Allora ne volete un po'!!!", "Oh! Asi que quereis un poco de esto!!!", "Oh! Demek bundan istiyorsunuz!!!" } },
    { 0xB2A2C53DU, { "Vous en voulez aussi !!!", "Wollt ihr auch noch was!!!", "Ne volete anche voi!!!", "Tu tambien quieres!!!", "Sen de mi istiyorsun!!!" } },
    { 0x9F78A164U, { "Trop de chiots...", "Zu viele Welpen...", "Troppi cuccioli...", "Demasiados cachorros...", "Cok fazla yaratik var..." } },
    { 0x6AA896A3U, { "Enfin la sortie !", "Endlich der Ausgang!", "Finalmente l'uscita!", "Por fin, la salida!", "Nihayet cikis yolu!" } },
    { 0x637A06BFU, { "Une ouverture vient d'apparaitre !", "Eine Offnung ist gerade erschienen!", "E appena apparsa un'apertura!", "Acaba de aparecer una abertura!", "Az once bir gecit acildi!" } },
    { 0xBA9F8ABCU, { "Je file d'ici !", "Ich bin weg hier!", "Me ne vado da qui!", "Me largo de aqui!", "Ben buradan gidiyorum!" } },
    { 0x50696B07U, { "Fuyez ! Fuyez !", "Lauft weg! Lauft weg!", "Scappate! Scappate!", "Huid! Huid!", "Kacin! Kacin!" } },
    { 0x6C900D1FU, { "Je sens l'odeur d'un Rahl.", "Ich rieche einen Rahl.", "Sento l'odore di un Rahl.", "Huelo a un Rahl.", "Bir Rahl kokusu aliyorum." } },
    { 0xC0F2C1EBU, { "Quelqu'un a entendu quelque chose ?", "Hat da gerade jemand etwas gehort?", "Qualcuno ha sentito qualcosa?", "Alguien oyo algo ahi?", "Az once oradan bir ses duyan oldu mu?" } },
    { 0x9752736EU, { "C'est vous qui venez de rugir ?", "Hast du da gerade gebrullt?", "Hai appena ruggito tu?", "Acabas de rugir ahi?", "Az once kukreyen sen miydin?" } },
    { 0xD985ABBAU, { "Maintenant, lavez-vous les mains !", "Jetzt Hande waschen!", "Ora lavatevi le mani!", "Ahora lavate las manos!", "Simdi ellerinizi yikayin!" } },
    { 0xD97A80F4U, { "On dirait que quelqu'un est mort la-dedans !", "Riecht, als ware da drin jemand gestorben!", "Sembra che qualcuno sia morto li dentro!", "Huele como si alguien hubiera muerto ahi dentro!", "Iceride birisi olmus gibi kokuyor!" } },
    { 0xC15043E9U, { "Je crois qu'il y a encore quelqu'un la-dedans.", "Ich glaube, da drin ist noch jemand.", "Penso che ci sia ancora qualcuno li dentro.", "Creo que todavia hay alguien ahi dentro.", "Sanirim iceride hala birisi var." } },
    { 0x3CA6889CU, { "Celui-ci est occupe.", "Hier ist besetzt.", "Questo e occupato.", "Este esta ocupado.", "Burasi dolu." } },
    { 0xA2DEDB0BU, { "J'entends un bruit de chasse d'eau derriere cette porte.", "Ich hore Spulgerausche hinter dieser Tur.", "Sento rumore di sciacquone dietro questa porta.", "Oigo ruidos de cisterna detras de esta puerta.", "Bu kapinin arkasindan sifon sesleri duyuyorum." } },
    { 0x5784FAF6U, { "Il y a quelque chose la-bas.", "Da druben ist etwas.", "C'e qualcosa la oltre.", "Hay algo al otro lado.", "Orada bir sey var." } },
    { 0xA9F4F3F9U, { "Comment puis-je aller la-bas ?", "Wie komme ich jetzt da hinuber?", "Ora come faccio ad arrivare laggiu?", "Ahora como puedo llegar hasta alli?", "Simdi karsiya nasil gecebilirim?" } },
    { 0x7B7DBD1AU, { "Ces mesures de securite sont plutot severes !", "Diese Sicherheitsmassnahmen sind ziemlich hart!", "Queste misure di sicurezza sono piuttosto dure!", "Estas medidas de seguridad son bastante duras!", "Bu guvenlik onlemleri biraz fazlaymis!" } },
    { 0xACCC094AU, { "Pourquoi n'ont-ils pas utilise une simple serrure a minuterie ?", "Warum konnten sie kein einfaches Zeitschloss benutzen?", "Perche non potevano usare una semplice serratura a tempo?", "Por que no pudieron usar un simple cierre temporizado?", "Neden basit bir zaman kilidi kullanmamislar ki?" } },
    { 0xD82EDCBBU, { "Cela pourrait bien nous servir.", "Das sieht aus, als konnte es nutzlich sein.", "Sembra che possa tornare utile.", "Esto parece que podria ser util.", "Bu bayagi ise yarayacak gibi gorunuyor." } },
    { 0xC58CC6AAU, { "Exactement la cle qu'il me faut.", "Genau der Schlussel, den ich brauche.", "Proprio la chiave che mi serve.", "Justo la llave que necesito.", "Tam da ihtiyacim olan anahtar." } },
    { 0x9934629EU, { "Une autre cle !", "Noch ein Schlussel!", "Un'altra chiave!", "Otra llave!", "Bir anahtar daha!" } },
    { 0x2A4F56E5U, { "Une cle pour la sortie peut-etre ?", "Vielleicht ein Schlussel fur den Ausgang?", "Una chiave per l'uscita forse?", "Quizas una llave para la salida?", "Belki de cikis anahtaridir?" } },
    { 0x1313CB92U, { "Des lemmings ?", "Lemminge?", "Lemming?", "Lemmings?", "Lemmingler mi?" } },
    { 0xCB4AECB2U, { "Oh non !!!", "Oh nein!!!", "Oh no!!!", "Oh no!!!", "Oh hayir!!!" } },
    { 0x65F1CAC6U, { "Ils doivent elever des lemmings ici !", "Die mussen hier Lemminge zuchten!", "Devono allevare lemming qui!", "Deben estar criando lemmings aqui!", "Burada lemming yetistiriyor olmalilar!" } },
    { 0x0D239DE7U, { "Une couveuse ? Encore plus a massacrer !!!", "Eine Brutstatte? Umso mehr zum Niedermetzeln!!!", "Un incubatoio? Ancora di piu da massacrare!!!", "Un criadero? Mas para masacrar!!!", "Kuluckahane mi? Katledecek daha cok sey var!!!" } },
    { 0x990C4677U, { "Ce niveau a l'air un peu complexe.", "Diese Ebene sieht etwas komplex aus.", "Questo livello sembra un po' complesso.", "Este nivel parece un poco complejo.", "Bu kat biraz karmasik gorunuyor." } },
    { 0x09A97BE6U, { "Une sortie !", "Ein Ausweg!", "Una via d'uscita!", "Una salida!", "Bir cikis yolu!" } },
    { 0x7F75A9B6U, { "Je n'aime pas cet endroit.", "Ich mag diesen Ort nicht.", "Non mi piace questo posto.", "No me gusta este lugar.", "Burasi hic hosuma gitmedi." } },
    { 0xBB2FF350U, { "Des passages concus sans logique... quelle etrangete.", "Unlogisch angelegte Korridore... wie seltsam.", "Passaggi costruiti senza logica... che strano.", "Pasajes disenados sin logica... que extrano.", "Mantiksizca tasarlanmis gecitler... ne kadar tuhaf." } },
    { 0x6FBBB15CU, { "Je me demande ou cela mene ?", "Wo das wohl hinfuhrt?", "Mi chiedo dove porti?", "Me pregunto a donde lleva esto?", "Acaba bu nereye cikiyor?" } },
    { 0x51CCD088U, { "Qu'est-ce que c'etait ?", "Was war das?", "Che cos'era?", "Que fue eso?", "O da neydi?" } },
    { 0xD524E35BU, { "Je deviens claustrophobe !", "Ich bekomme Platzangst!", "Mi sta venendo la claustrofobia!", "Me esta dando claustrofobia!", "Klostrofobim tutmaya basladi!" } },
    { 0x244F4349U, { "Ce bouton pourrait m'aider !", "Dieser Knopf konnte mir helfen!", "Questo pulsante potrebbe aiutarmi!", "Este boton podria ayudarme!", "Bu dugme isime yarayabilir!" } },
    { 0x8577BCB0U, { "Un ascenseur !", "Ein Aufzug!", "Un ascensore!", "Un ascensor!", "Bir asansor!" } },
    { 0xF4BDFE3EU, { "Controles reinitialises (J1 Souris+Clav, J2-J4 Clavier)", "Steuerung zuruckgesetzt (S1 Maus+Tast, S2-S4 Tastatur)", "Controlli ripristinati (G1 Mouse+Tast, G2-G4 Tastiera)", "Controles reiniciados (J1 Raton+Tecl, J2-J4 Teclado)", "Kontroller sifirlandi (O1 Fare+Tus, O2-O4 Klavye)" } },
    { 0x2985BD05U, { "Toutes les touches reinitialisees par defaut", "Alle Tastenbelegungen auf Standard zuruckgesetzt", "Tutti i tasti ripristinati ai valori predefiniti", "Todas las teclas reiniciadas por defecto", "Tum tus atamalari varsayilana sifirlandi" } },
    { 0xE60374BCU, { "Modification annulee", "Tastenbelegung abgebrochen", "Modifica tasto annullata", "Asignacion cancelada", "Tus atama iptal edildi" } },
    { 0x8FEB69B4U, { "Appuyez sur une touche (ECHAP annule)", "Beliebige Taste drucken (ESC bricht ab)", "Premi un tasto qualsiasi (ESC annulla)", "Pulsa cualquier tecla (ESC cancela)", "Atamak icin bir tusa basin (ESC iptal)" } },
    { 0x3A49FE1AU, { "Emplacement vide - choisissez un emplacement occupe", "Platz ist leer - belegten Platz wahlen", "Slot vuoto - seleziona uno slot occupato", "Ranura vacia - selecciona una ranura ocupada", "Kayit bos - dolu bir kayit secin" } },
    { 0x44BE31D8U, { "L'emplacement selectionne est vide !", "Der gewahlte Platz ist leer!", "Lo slot selezionato e vuoto!", "La ranura seleccionada esta vacia!", "Secilen kayit bos!" } },
    { 0x5BE1E97EU, { "Seul l'hote peut sauvegarder en multijoueur !", "Nur der Host kann im Online-Mehrspieler speichern!", "Solo l'Host puo salvare in Multigiocatore Online!", "Solo el Host puede guardar en Multijugador Online!", "Cevrimici oyunda sadece Kurucu kayit yapabilir!" } },
};

static inline const char *hg_tr_hash(uint32_t h, int L) {
    if (L <= 0 || L >= 6) return NULL;
    for (size_t i = 0; i < sizeof(k_scrolly_tr_table) / sizeof(k_scrolly_tr_table[0]); i++) {
        if (k_scrolly_tr_table[i].hash == h) {
            return k_scrolly_tr_table[i].t[L - 1];
        }
    }
    return NULL;
}

/* Universal key -> language L (0=ENG, 1=FRE, 2=GER, 3=ITA, 4=SPA, 5=TUR) lookup */
static inline const char *hg_tr(const char *key, int L) {
    if (!key || L <= 0 || L >= 6) return key;
    const char *hit = hg_tr_hash(hg_tr_fnv1a_norm(key), L);
    return hit ? hit : key;
}

static inline const char *hg_tr_status(const char *st_txt, int L, char *out_buf, size_t out_cap) {
    if (!st_txt || L <= 0 || L >= 6) return st_txt;
    const char *exact = hg_tr(st_txt, L);
    if (exact != st_txt) return exact;
    unsigned u1 = 0, u2 = 0;
    if (strncmp(st_txt, "Saved MP Slot ", 14) == 0) {
        u1 = (unsigned)atoi(st_txt + 14);
        static const char * const fmt[6] = {
            "Saved MP Slot %u", "Emplacement MP %u sauvegarde", "MP-Platz %u gespeichert",
            "Slot MP %u salvato", "Ranura MP %u guardada", "MP Kayit %u kaydedildi"
        };
        snprintf(out_buf, out_cap, fmt[L], u1);
        return out_buf;
    }
    if (strncmp(st_txt, "Saved Slot ", 11) == 0) {
        u1 = (unsigned)atoi(st_txt + 11);
        static const char * const fmt[6] = {
            "Saved Slot %u", "Emplacement %u sauvegarde", "Platz %u gespeichert",
            "Slot %u salvato", "Ranura %u guardada", "Kayit %u kaydedildi"
        };
        snprintf(out_buf, out_cap, fmt[L], u1);
        return out_buf;
    }
    if (strncmp(st_txt, "Deleted MP Save Slot ", 21) == 0 || strncmp(st_txt, "Deleted Save Slot ", 18) == 0) {
        u1 = (unsigned)atoi(st_txt + (strncmp(st_txt, "Deleted MP ", 11) == 0 ? 21 : 18));
        static const char * const fmt[6] = {
            "Deleted Save Slot %u", "Emplacement %u supprime", "Platz %u geloscht",
            "Slot %u eliminato", "Ranura %u borrada", "Kayit %u silindi"
        };
        snprintf(out_buf, out_cap, fmt[L], u1);
        return out_buf;
    }
    if (strncmp(st_txt, "Player count mismatch! Save requires ", 37) == 0) {
        u1 = (unsigned)atoi(st_txt + 37);
        const char *lh = strstr(st_txt + 37, "Lobby has ");
        u2 = lh ? (unsigned)atoi(lh + 10) : 0;
        static const char * const fmt[6] = {
            "Player count mismatch! Save requires %uP, Lobby has %uP.",
            "Nombre de joueurs incompatible ! Sauvegarde: %uJ, Salon: %uJ.",
            "Spieleranzahl stimmt nicht! Spielstand: %uS, Lobby: %uS.",
            "Numero giocatori non valido! Salvataggio: %uG, Lobby: %uG.",
            "Numero de jugadores no coincide! Partida: %uJ, Sala: %uJ.",
            "Oyuncu sayisi uyumsuz! Kayit %uP gerektiriyor, Lobide %uP var."
        };
        snprintf(out_buf, out_cap, fmt[L], u1, u2);
        return out_buf;
    }
    return st_txt;
}

static inline const uint8_t *hg_scrolly_translate_msg(int L, const uint8_t *msg, uint8_t *out_buf, size_t out_cap) {
    if (!msg || L <= 0 || L >= 6 || !out_buf || out_cap < 32) return msg;
    const char *s = (const char *)msg;

    /* 1. Quoted message (e.g. "   \x1b5 \"...\"") */
    const char *q1 = strchr(s, '"');
    const char *q2 = q1 ? strrchr(q1 + 1, '"') : NULL;
    if (q1 && q2 && q2 > q1) {
        size_t pre_len  = (size_t)(q1 - s);
        size_t body_len = (size_t)(q2 - (q1 + 1));
        const char *tr = hg_tr_hash(hg_tr_fnv1a_norm_slice(q1 + 1, body_len), L);
        if (tr) {
            if (pre_len > 16) pre_len = 16;
            memcpy(out_buf, s, pre_len);
            snprintf((char *)(out_buf + pre_len), out_cap - pre_len, "\"%s\"   ", tr);
            return out_buf;
        }
    }

    /* 2. Unquoted message starting with control code 1..3 */
    const char *body = (s[0] >= 1 && s[0] <= 3) ? (s + 1) : s;
    uint8_t col_code = (s[0] >= 1 && s[0] <= 3) ? (uint8_t)s[0] : 1;
    size_t blen = strlen(body);
    while (blen > 0 && body[blen - 1] == ' ') blen--;

    const char *tr2 = hg_tr_hash(hg_tr_fnv1a_norm_slice(body, blen), L);
    if (tr2) {
        snprintf((char *)out_buf, out_cap, "%c%s   ", (char)col_code, tr2);
        return out_buf;
    }

    /* 3. Dynamic engine event templates */
    const char *p = NULL;
    if ((p = strstr(body, " HAS EXITED THE MISSION ZONE!")) != NULL) {
        static const char * const fmt[6] = {
            "%.*s HAS EXITED THE MISSION ZONE!", "%.*s A QUITTE LA ZONE DE MISSION !",
            "%.*s HAT DIE MISSIONSZONE VERLASSEN!", "%.*s HA LASCIATO LA ZONA DI MISSIONE!",
            "%.*s HA SALIDO DE LA ZONA DE MISION!", "%.*s GOREV BOLGESINDEN CIKIS YAPTI!"
        };
        out_buf[0] = col_code;
        snprintf((char *)(out_buf + 1), out_cap - 1, fmt[L], (int)(p - body), body);
        strncat((char *)out_buf, "   ", out_cap - strlen((char *)out_buf) - 1);
        return out_buf;
    }
    if ((p = strstr(body, " HAS BEEN KILLED IN ACTION!")) != NULL) {
        static const char * const fmt[6] = {
            "%.*s HAS BEEN KILLED IN ACTION!", "%.*s A ETE TUE AU COMBAT !",
            "%.*s WURDE IM EINSATZ GETOTET!", "%.*s E STATO UCCISO IN AZIONE!",
            "%.*s HA MUERTO EN COMBATE!", "%.*s CATISMADA OLDU!"
        };
        out_buf[0] = col_code;
        snprintf((char *)(out_buf + 1), out_cap - 1, fmt[L], (int)(p - body), body);
        strncat((char *)out_buf, "   ", out_cap - strlen((char *)out_buf) - 1);
        return out_buf;
    }
    if ((p = strstr(body, " RESTORED FITNESS.")) != NULL) {
        static const char * const fmt[6] = {
            "%.*s RESTORED FITNESS.", "%.*s A RECUPERE DE LA SANTE.",
            "%.*s HAT GESUNDHEIT WIEDERHERGESTELLT.", "%.*s HA RIPRISTINATO LA SALUTE.",
            "%.*s HA RECUPERADO SALUD.", "%.*s SAGLIGINI YENILEDI."
        };
        out_buf[0] = col_code;
        snprintf((char *)(out_buf + 1), out_cap - 1, fmt[L], (int)(p - body), body);
        strncat((char *)out_buf, "   ", out_cap - strlen((char *)out_buf) - 1);
        return out_buf;
    }
    if ((p = strstr(body, " LOOTED ITEM FROM ")) != NULL) {
        static const char * const fmt[6] = {
            "%.*s LOOTED ITEM.", "%.*s A RECUPERE UN OBJET.",
            "%.*s HAT GEGENSTAND ERBEUTET.", "%.*s HA RACCOLTO UN OGGETTO.",
            "%.*s HA RECOGIDO UN OBJETO.", "%.*s ESYAYI ALDI."
        };
        out_buf[0] = col_code;
        snprintf((char *)(out_buf + 1), out_cap - 1, fmt[L], (int)(p - body), body);
        strncat((char *)out_buf, "   ", out_cap - strlen((char *)out_buf) - 1);
        return out_buf;
    }
    if ((blen == 10 && strncmp(body, "GAME SAVED", 10) == 0) || strncmp(body, "GAME SAVED TO ", 14) == 0) {
        static const char * const s_saved[6] = {
            "GAME SAVED", "PARTIE SAUVEGARDEE", "SPIEL GESPEICHERT",
            "PARTITA SALVATA", "PARTIDA GUARDADA", "OYUN KAYDEDILDI"
        };
        snprintf((char *)out_buf, out_cap, "%c%s   ", (char)col_code, s_saved[L]);
        return out_buf;
    }
    if ((blen == 11 && strncmp(body, "GAME LOADED", 11) == 0) || strncmp(body, "GAME LOADED FROM ", 17) == 0) {
        static const char * const s_loaded[6] = {
            "GAME LOADED", "PARTIE CHARGEE", "SPIEL GELADEN",
            "PARTITA CARICATA", "PARTIDA CARGADA", "OYUN YUKLENDI"
        };
        snprintf((char *)out_buf, out_cap, "%c%s   ", (char)col_code, s_loaded[L]);
        return out_buf;
    }
    if (strncmp(body, "SAVE SLOT ", 10) == 0 && strstr(body, " IS EMPTY") != NULL) {
        int slot_n = atoi(body + 10);
        static const char * const fmt[6] = {
            "SAVE SLOT %d IS EMPTY!", "EMPLACEMENT %d VIDE !", "SPEICHERPLATZ %d IST LEER!",
            "SLOT %d VUOTO!", "RANURA %d VACIA!", "KAYIT YUVASI %d BOS!"
        };
        out_buf[0] = col_code;
        snprintf((char *)(out_buf + 1), out_cap - 1, fmt[L], slot_n);
        strncat((char *)out_buf, "   ", out_cap - strlen((char *)out_buf) - 1);
        return out_buf;
    }

    return msg;
}

#endif /* HG_SCROLLY_TR_H */
