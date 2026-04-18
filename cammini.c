#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <errno.h>
#include <unistd.h>
#include <semaphore.h>
#include "xerrori.h"
#include <sys/times.h>

#define BUF_SIZE 10
#define QUI __LINE__,__FILE__

typedef struct {
    int codice;
    char *nome;
    int anno;
    int numcop;
    int *cop;
} attore;

typedef struct {
    attore *attori;
    int len_attori;
    char **buffer;
    int *pcindex;
    pthread_mutex_t *pmu;
    sem_t *sem_free_slots, *sem_data_items;
} dati;

typedef struct {
    int a, b;
    attore *attori;
    int len_attori;
} info_cammino;

typedef struct struct_nodo {
    int codice;
    struct struct_nodo *left, *right;
} nodo;

typedef struct nodo_coda {
    int codice;
    struct nodo_coda *next;
} nodo_coda;

typedef struct {
    nodo_coda *head, *tail;
} Coda;

typedef struct {
	volatile sig_atomic_t fase_lettura_pipe; // OSS: un'alternativa sarebbe stata un mutex
	volatile sig_atomic_t arrivato;
} gestore;

// compare per ricerca binaria
int cmp_codice(const void *a, const void *b) {
    int ca = *(int *)a;
    int cb = ((attore *)b)->codice;
    return ca - cb;
}

// parsing nomi.txt
attore *carica_nomi(const char *filename, int *dim) {

    FILE *f = xfopen(filename, "r", QUI);

    int tota = 10000, cont = 0;

    attore *attori = malloc(tota * sizeof(attore));
    if (attori == NULL) xtermina("malloc attori fallita", QUI);

    // ciclo di lettura dal file
    char *buffer = NULL;    // usate da getline()
    size_t len = 0;         // vengono riutilizzate ad ogni iterazione

    while (true) {
        // realloc array attori se non basta 
        if (cont == tota) {
            tota *= 2;
            attori = realloc(attori, tota * sizeof(attore));
            if (attori == NULL) xtermina("realloc attori fallita", QUI);
        }

        // leggi linea dal file salvando contenuto in buffer
        ssize_t e = getline(&buffer, &len, f);

        if(e<0) {  // segnala la fine del file
            free(buffer);  // dealloco il buffer usato per contenere le linee 
            break;         // esci dal ciclo di lettura 
        }

        // Leggo i tre token di buffer
        char *s = strtok(buffer, "\t");
        attori[cont].codice = atoi(s);

        s = strtok(NULL, "\t");
        attori[cont].nome = strdup(s);

        s = strtok(NULL, "\t");
        attori[cont].anno = atoi(s);
        
        attori[cont].numcop = 0;
        attori[cont].cop = NULL;

        cont++;
    }

    if (fclose(f) != 0) xtermina("Errore chiusura file nomi.txt", QUI);
    
    *dim = cont;

    // realloc corretta per attori
    attori = realloc(attori, cont * sizeof(attore));
    if (attori == NULL) xtermina("realloc attori fallita", QUI);

    return attori;
}

// consumatore: legge dal buffer ed inizializza numcop/cop
void *tbody(void *arg) {

    dati *d = (dati *)arg;

    char *linea;

    while (1) {
        // sezione critica: leggo la stringa dal buffer
        sem_wait(d->sem_data_items);
        pthread_mutex_lock(d->pmu);

        linea = d->buffer[*(d->pcindex) % BUF_SIZE];
        (*(d->pcindex))++;

        pthread_mutex_unlock(d->pmu);
        sem_post(d->sem_free_slots);

        if (linea == NULL) break; // se il produttore mi ha inviato NULL mi fermo

        char *rimanenza; // variabile utilizzato da strtok_r per memorizzare dove rimasta al passo precedente (equivalente della variabile statica interna per strtok)
        char *token = strtok_r(linea, "\t", &rimanenza);
        int codice = atoi(token);

        token = strtok_r(NULL, "\t", &rimanenza); // numcop
        int numcop = atoi(token);

        int *cop = malloc(numcop * sizeof(int));
        if (cop == NULL) xtermina("malloc cop fallita", QUI);

        for (int i = 0; i < numcop; i++) {
            token = strtok_r(NULL, "\t", &rimanenza); // cop
            cop[i] = atoi(token);
        }

        // ricerco l'attore e gli aggiungo le informazioni mancanti
        attore *a = bsearch(&codice, d->attori, d->len_attori, sizeof(attore), cmp_codice);
        if (a == NULL) xtermina("bsearch fallita", QUI);

        a->numcop = numcop;
        a->cop = cop;

        free(linea);
        // OSS: la variabile 'rimanenza' non punta a memoria allocata dinamicamente, 
        // viene inizializzata da strtok_r per riferimento, per tanto non serve la free(rimanenza)
    }
    
    pthread_exit(NULL);
}

void *tgestore(void *arg) {
	gestore *g = (gestore *)arg;
	
    sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, SIGINT); 
    
    int sig;

	fprintf(stdout, "PID processo: %d\n", getpid());

    while (1) {
		
		// ricordiamoci che sigwait restituisce 0 se tutto ok, e un valore diverso da 0 se errore
        if (sigwait(&set, &sig) != 0) xtermina("Errore sigwait", QUI);

        if (sig == SIGINT) {
            if (!g->fase_lettura_pipe) fprintf(stderr, "Costruzione del grafo in corso\n");
            else{
				g->arrivato = 1; // flag per sapere se una volta uscito devo automandarmi il segnale oppure no
				break;
			}
        }
    }
    return NULL;
}

// shuffle/unshuffle
int shuffle(int n) {
    return ((((n & 0x3F) << 26) | ((n >> 6) & 0x3FFFFFF)) ^ 0x55555555);
}
int unshuffle(int n) {
    return ((((n >> 26) & 0x3F) | ((n & 0x3FFFFFF) << 6)) ^ 0x55555555);
}

// funzione che inserisce un nuovo nodo nell'ABR
// - Se è il primo lo crea e lo ritorna (radice)
// - altrimenti lo piazza opportunamente (dx/sx in maniera ricorsiva) e ritorna l'albero aggiornato
nodo *inserisci(nodo *radice, int codice) {
    if (radice == NULL) {
        nodo *n = malloc(sizeof(nodo));
        if (n == NULL) xtermina("Errore malloc nodo ABR fallita", QUI);
        n->codice = codice;
        n->left = n->right = NULL;
        return n;
    }
    if (codice < radice->codice) radice->left = inserisci(radice->left, codice);
    else if (codice > radice->codice) radice->right = inserisci(radice->right, codice);
    return radice;
}

// funzione che cerca un nodo nell'ABR
int cerca(nodo *radice, int codice) {
    if (radice == NULL) return 0;
    if (codice == radice->codice) return 1;
    if (codice < radice->codice) return cerca(radice->left, codice);
    return cerca(radice->right, codice);
}

// funzione che libera la memoria occupata dall'ABR in maniera ricorsiva
void distruggi_abr(nodo *radice) {
    if (!radice) return;
    distruggi_abr(radice->left);
    distruggi_abr(radice->right);
    free(radice);
}

// funzione che inizializza la Coda
void init_coda(Coda *c) {
    c->head = c->tail = NULL;
}

// funzione che ritorna true/false a seconda che la Coda sia vuota o meno
int coda_vuota(Coda *c) {
    return c->head == NULL;
}

// aggiunge un elemento in fondo alla coda
void enqueue(Coda *c, int cod) {
	
	// creo un nuovo nodo
    nodo_coda *nuovo = malloc(sizeof(nodo_coda));
    if (nuovo == NULL) xtermina("Errore malloc nodo_coda fallita", QUI);
    nuovo->codice = cod;
    nuovo->next = NULL;

    if (c->tail == NULL) { // se la coda è vuota head e tail puntano al nuovo nodo
        c->tail = nuovo;
        c->head = c->tail;
    } else { // altrimenti imposto che il nodo vecchio (precedente) punti al nuovo 
        c->tail->next = nuovo; // collega il nuovo nodo alla fine
        c->tail = nuovo; // aggiorno il punatatore tail (coda)
    }
}

// rimuove l'elemento in testa alla coda e restiruisce il suo codice
int dequeue(Coda *c) {
    if (coda_vuota(c)) xtermina("dequeue da coda vuota", QUI);
    
    nodo_coda *tmp = c->head; // mi memorizzo il nodo da rimuovere
    int cod = tmp->codice; // estrapolo dal nodo il campo codice che è il dato da restituire
    c->head = tmp->next; // sposto il puntatore di head al secondo nodo che diventerà il nuovo primo
    if (c->head == NULL) c->tail = NULL; // se si trattva dell'ultimo nodo allora aggiorno anche la coda settandola a NULL
    
    free(tmp); // libero il nodo temporaneo che era stato allocato con malloc in bfs
    return cod;
}

// funzione che libera memoria allocata per la Coda
void distruggi_coda(Coda *c) {
    while (!coda_vuota(c)) dequeue(c);
}

// funzione che restituisce l'indice da utilizzare nell'array padri
int indice_attore(int codice, attore *attori, int len) {
    attore *trovato = bsearch(&codice, attori, len, sizeof(attore), cmp_codice); // restituisce il puntatore dell'attore nell'array
    if (!trovato) xtermina("Attore non trovato", QUI); // per sicurezza
    return trovato - attori; // indice nell’array attori che poi utilizzo nell'array padri
    
    /*
		Da teoria: se abbiamo due puntatori a elementi nello stesso array, possiamo fare la sottrazione tra puntatori 
		per sapere quanti elementi ci sono tra loro.

		-	trovato è &attori[i]
		-	attori è &attori[0]

		(trovato - attori) ci dice quanti elementi ci sono dal primo elemento attori[0] fino ad attori[i], ossia i
    */
}

int *bfs(int a, int b, attore *attori, int len, int *lunghezza) {
	
    Coda coda; // coda dei nodi visitati
    init_coda(&coda);

    int *padri = malloc(len * sizeof(int)); // per sapere, preso un nodo, da quale altro nodo ci sono arrivato
    if (padri == NULL) xtermina("Errore malloc padri in bfs", QUI);
    for (int i=0; i<len; i++) padri[i] = -2; // valore di default per inizializzare l'array (non posso mettere -1 perche -1 = radice)

    enqueue(&coda, a); // aggiungo la radice 'a' alla coda
    // int idx = indice_attore(a, attori, len); ottengo l'indice dell'attore
    padri[indice_attore(a, attori, len)] = -1; // setto a -1 perche ho appena caricato la radice che abbiamo detto ha padre -1

    nodo *explored = NULL; // ABR che tiene traccia dei codici degli attori gia visitati
    explored = inserisci(explored, shuffle(a)); // inserisco il primo nodo (radice)

    bool trovato = false;

    while (!coda_vuota(&coda)) {
        int cod_corr = dequeue(&coda); // estraggo il nodo dalla coda
        attore *att = bsearch(&cod_corr, attori, len, sizeof(attore), cmp_codice); // faccio la bsearch per ottenere l'attore a partire dal suo codice
        if (!att) continue; // per sicurezza

        for (int i=0; i<att->numcop; i++) { // scorro tutti i coperatori
			
            int coperatore_figlio = att->cop[i];
            int codice_figlio = shuffle(coperatore_figlio);
            if (cerca(explored, codice_figlio)) continue; // controllo se è gia presente nell'ABR, perche in tal caso non lo metto e continuo a visitare nodi che non ho ancora visitato
            explored = inserisci(explored, codice_figlio); // altrimenti lo inserisco nella posizione corretta e ritorno l'ABR aggiornato

			enqueue(&coda, coperatore_figlio); // lo inserisco nella coda

            padri[indice_attore(coperatore_figlio, attori, len)] = cod_corr; // stessa cosa di prima ma qua, in tale posizione setto il codice del padre (nodo estratto dalla coda)
			
            // se trovo il nodo che stavo cercando termino la bfs
            if (coperatore_figlio == b) {
                trovato = true;
                break;
            }
        }
        if (trovato) break;
    }

    int *percorso = NULL;
    if (trovato) {
        int corr = b, cont = 0;
        // devo riscorrere all'indietro tutti i padri
        while (corr != -1) { // -1 perche in tal caso sono risalito alla radice
            cont++;
            corr = padri[indice_attore(corr, attori, len)];
        }

        percorso = malloc(cont * sizeof(int));
        if (percorso == NULL) xtermina("Errore malloc percorso", QUI);

        corr = b;
        for (int i=(cont-1); i>=0; i--) {
            percorso[i] = corr;
            corr = padri[indice_attore(corr, attori, len)];
        }
        *lunghezza = cont; // per ritornare la lunghezza dell'array al main
    }

    free(padri);
    distruggi_abr(explored);
    distruggi_coda(&coda);
    return percorso;
}

void *cammino_minimo(void *arg) {
    info_cammino *c = (info_cammino *)arg;

    // inizia misurazione runtime
    clock_t start = times(NULL);

    int a = c->a, b = c->b;
    attore *attori = c->attori;
    int len = c->len_attori;

    char *nomefile;
    int e = asprintf(&nomefile, "%d.%d", a, b);
    if (e == -1) xtermina("Allocazione in asprintf nomefile fallita", QUI);
    
    // apro il file a.b in scrittura
    FILE *f_ab = fopen(nomefile, "w");
    if (f_ab == NULL){
		free(nomefile);
        free(c);
        xtermina("Errore apertura file output a.b", QUI);
    }

    attore *sorg = bsearch(&a, attori, len, sizeof(attore), cmp_codice);
    attore *dst = bsearch(&b, attori, len, sizeof(attore), cmp_codice);

    if (!sorg) {
        fprintf(f_ab, "codice %d non valido\n", a);
        fprintf(stdout, "%d.%d: codice %d non valido\n", a, b, a);
        fclose(f_ab);
		free(nomefile);
		free(c);
		return NULL;
    }
    if (!dst) {
        fprintf(f_ab, "codice %d non valido\n", b);
        fprintf(stdout, "%d.%d: codice %d non valido\n", a, b, b);
        fclose(f_ab);
		free(nomefile);
		free(c);
		return NULL;
    }
    
    if (sorg != dst) {
		int lunghezza = 0;
		int *cammino = bfs(a, b, attori, len, &lunghezza);

		if (!cammino) {
			fprintf(f_ab, "non esistono cammini da %d a %d\n", a, b);
			fprintf(stdout, "%d.%d: Nessun cammino. ", a, b);
		} else {
			for (int i=0; i<lunghezza; i++) {
				attore *a = bsearch(&cammino[i], attori, len, sizeof(attore), cmp_codice);
				fprintf(f_ab, "%d\t%s\t%d\n", a->codice, a->nome, a->anno);
			}
			fprintf(stdout, "%d.%d: Lunghezza minima %d. ", a, b, lunghezza - 1);
			free(cammino);
		}
	}else{
		fprintf(stdout, "%d.%d: Lunghezza minima (è l'attore stesso)%d. ", a, b, 0);
	}

    // termina misurazione runtime
    clock_t end = times(NULL);
    
    // calcolo tempo di esecuzione totale
    double elapsed_time = (double)(end - start) / sysconf(_SC_CLK_TCK);
    fprintf(stdout, "Tempo di elaborazione %.2f secondi\n", elapsed_time);

    fclose(f_ab);
    free(nomefile);
    free(c);
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Uso: cammini.out nomi.txt grafo.txt numconsumatori\n");
        exit(1);
    }

    int num_cons = atoi(argv[3]);
    if (num_cons <= 0) xtermina("numconsumatori non valido", QUI);
    
    // definisco l'insieme dei segnali da gestire con sigwait()
    /*
		pthread_sigmask(SIG_BLOCK, ...) nel main() serve a bloccare SIGINT per tutti i thread (compresi quelli che verranno creati dopo),
		poi solamente il thread gestore (dove c'è sigwait) può riceverlo.
		Questo evita che un SIGINT arrivi al main o ai thread consumatori.
    */
	sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, SIGINT);
	
	if (pthread_sigmask(SIG_BLOCK, &set, NULL) != 0)
		xtermina("Errore pthread_sigmask", QUI);
		
	gestore *g = malloc(sizeof(g)); // alloco la struct contenente le informazioni che servono al thread gestore
	if (g == NULL) xtermina("Errore malloc struct gestore", QUI);
    // inizializzo i campi
	g->fase_lettura_pipe = 0;
	g->arrivato = 0;
		
	// creo thread gestore dei segnali
	pthread_t th_sig;
	xpthread_create(&th_sig, NULL, tgestore, g, QUI);

    // creo l'array attori e lo ordino per codice crescente per la bsearch()
    int len_attori = 0;
    attore *attori = carica_nomi(argv[1], &len_attori);
    qsort(attori, len_attori, sizeof(attore), cmp_codice);

    // inizializzo i dati per i thread consumatori
    char *buffer[BUF_SIZE];
    int pindex = 0, cindex = 0;
    pthread_t consumatori[num_cons];
    dati ac[num_cons];
    pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    sem_t sem_free_slots, sem_data_items;

    xsem_init(&sem_free_slots, 0, BUF_SIZE, QUI);
    xsem_init(&sem_data_items, 0, 0, QUI);

    // avvio i consumatori
    for (int i = 0; i < num_cons; i++) {
        ac[i].attori = attori;
        ac[i].len_attori = len_attori;
        ac[i].buffer = buffer;
        ac[i].pcindex = &cindex;
        ac[i].sem_free_slots = &sem_free_slots;
        ac[i].sem_data_items = &sem_data_items;
        ac[i].pmu = &mu;
        xpthread_create(&consumatori[i], NULL, tbody, &ac[i], QUI);
    }

    // produttore: legge un'intera linea da grafo.txt e la scrive nel buffer
    FILE *f = xfopen(argv[2], "r", QUI);
    char *linea = NULL;
    size_t len = 0;

    while (true) {
        // legge una linea dal file e la salva in 'linea'
        ssize_t e = getline(&linea,&len,f);

        if(e<0) {  // segnala la fine del file
            free(linea);  // dealloco il buffer usato per contenere le linee lette
            break;         // esco dal ciclo di lettura 
        }

        /* OSS:
            La funzione getline() salva ciò che legge in linea.
            Tutti gli elementi di buffer[] (le stringhe per i consumatori) punteranno allo stesso puntatore linea, che cambia ad ogni ciclo.
            Questo significa che tutti i consumatori riceveranno in realtà l’ultima riga letta, perché i precedenti contenuti sono stati sovrascritti.

            Per evitare questo problema, dobbiamo creare una copia della riga prima di salvarla nel buffer, cosi che:
            -   Ogni riga ha la sua copia separata in memoria
            -   Ogni consumatore riceve una riga diversa e corretta
            -   Quando il consumatore ha finito, può fare free(linea) e la memoria della strdup viene liberata correttamente
        */

        char *copia = strdup(linea); // alloca nuova memoria con il contenuto di linea (faccio la copia)
        if (copia == NULL) xtermina("strdup fallita", QUI);

        // sezione critica: scrivo la stringa sul buffer
        sem_wait(&sem_free_slots);
        pthread_mutex_lock(&mu);

        buffer[pindex % BUF_SIZE] = copia;
        pindex++;

        pthread_mutex_unlock(&mu);
        sem_post(&sem_data_items);
    }

    if (fclose(f) != 0) xtermina("Errore chiusura file grafo.txt", QUI);

    // manda segnale di terminazione (NULL) per i thread consumatori
    for (int i = 0; i < num_cons; i++) {
        sem_wait(&sem_free_slots);
        pthread_mutex_lock(&mu);

        buffer[pindex % BUF_SIZE] = NULL;
        pindex++;

        pthread_mutex_unlock(&mu);
        sem_post(&sem_data_items);
    }

    // join thread consumatori
    for (int i = 0; i < num_cons; i++)
        xpthread_join(consumatori[i], NULL, QUI);

    // distruggo le risorse utilizzate
    sem_destroy(&sem_free_slots);
    sem_destroy(&sem_data_items);
    pthread_mutex_destroy(&mu);

	// fase di lettura della pipe
	g->fase_lettura_pipe = 1;
	
	if (mkfifo("cammini.pipe", 0666) == -1 && errno != EEXIST)
		xtermina("Errore creazione mkfifo cammini.pipe", QUI);

	// apro il file descriptor associato alla pipe cammini.pipe in modalita sola lettura
	int fd_pipe = open("cammini.pipe", O_RDONLY);
	if (fd_pipe < 0)
		xtermina("Errore apertura fd_pipe cammini.pipe", QUI);

    // ciclo di lettura pipe
	int a, b;
	while(!g->arrivato){
        // leggo i due valori
		ssize_t ea = read(fd_pipe, &a, sizeof(a));
		if (ea <= 0) break;
		ssize_t eb = read(fd_pipe, &b, sizeof(b));
		if (eb <= 0) break;
		
        // alloco la struct con le info da passare al thread per la ricerca del cammino minimo
		info_cammino *c = malloc(sizeof(info_cammino));
		if (c == NULL) xtermina("Errore malloc info_cammino", QUI);
		c->a = a;
		c->b = b;
		c->attori = attori;
		c->len_attori = len_attori;
		
		pthread_t t_camm;
		xpthread_create(&t_camm, NULL, cammino_minimo, c, QUI); // thread che avvio per ogni coppia (a, b) letta dalla pipe
		
		// non mi serve la join e quindi utilizzo detach che serve per
		// rilasciare le risorse in automatico e non avere memory leak,
		// cosa che potrebbe succedere se non facessi ne l'uno ne l'altro.
		xpthread_detach(t_camm, QUI);
	}
	
	xclose(fd_pipe, QUI);
	
	if (unlink("cammini.pipe") != 0)
		xtermina("Errore nella rimozione della pipe cammini.pipe", QUI);

	if (!g->arrivato){
		kill(getpid(), SIGINT); // se il segnale non è arrivato in fase di lettura lo mando io
	}
	
	sleep(20); // attesa
	
    // join del thread gestore
	xpthread_join(th_sig, NULL, QUI);

    // libero la memoria allocata
    for (int i = 0; i < len_attori; i++) {
		free(attori[i].nome);
		free(attori[i].cop); // tanto se NULL, free(NULL) è Safe in C
	}
	free(attori);
	
	free(g);

    return 0;
}
