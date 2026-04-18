# Multi-threaded Graph Pathfinding: IMDB Actor Connections

Questo repository contiene un sistema ad alte prestazioni per la costruzione di grafi e il calcolo dei cammini minimi tra attori cinematografici, basato sui dataset reali di **IMDB**. Il progetto combina la manipolazione dei dati in **Java** con un motore di calcolo parallelo in **C**, ottimizzato per gestire grandi volumi di dati e garantire la sincronizzazione tra thread.

---

## Architettura del Sistema

Il progetto è diviso in due componenti principali che comunicano tramite sistemi di IPC (Inter-Process Communication):

1.  **Data Processing (Java):** Parsing efficiente dei dataset TSV di IMDB e costruzione del grafo delle collaborazioni.
2.  **Pathfinding Engine (C):** Calcolo dei cammini minimi (Breadth-First Search) utilizzando un'architettura multi-threaded, code dinamiche e gestione avanzata dei segnali POSIX.

---

## Analisi Tecnica

### 1. Parsing Efficiente e Filtraggio (Java)
Il modulo `CreaGrafo.java` elabora il file `name.basics.tsv` ottimizzando l'occupazione di memoria:
*   **Lettura a blocchi:** Utilizzo di `BufferedReader` per gestire file di grandi dimensioni senza saturare la RAM.
*   **Data Cleaning:** Filtraggio immediato dei record incompleti (mancanza di `birthYear`) o non pertinenti (esclusione di figure professionali diverse da attori/attrici).
*   **Normalizzazione:** Conversione degli identificatori IMDB (es. `nm0000001`) in interi per velocizzare le operazioni di ricerca e risparmiare spazio nelle strutture dati.

### 2. Motore di Calcolo BFS (C)
L'algoritmo di ricerca del cammino minimo è implementato in C per garantire prestazioni massime:
*   **Coda FIFO Dinamica:** Implementazione di una struttura a puntatori (`head`/`tail`) per gestire frontiere di ricerca di dimensioni arbitrarie.
*   **Ottimizzazione della Ricerca:** Per tracciare i nodi visitati viene utilizzato un **Albero Binario di Ricerca (ABR)**. 
    *   *Bilanciamento:* Per evitare il degradamento delle prestazioni, i codici degli attori subiscono un processo di **shuffling bitwise** prima dell'inserimento, garantendo una distribuzione equilibrata dei nodi.
*   **Ricostruzione del Cammino:** Utilizzo dell'aritmetica dei puntatori e della ricerca binaria (`bsearch`) per risalire l'albero dei padri in tempo $O(\log n)$.

### 3. Concorrenza e Sincronizzazione
Il software sfrutta il paradigma multi-threading per elaborare più richieste simultaneamente:
*   **Thread Detached:** I thread BFS sono creati in modalità *detached* per garantire il rilascio automatico delle risorse.
*   **Sincronizzazione:** Gestione delle sezioni critiche tramite **Mutex** e **Semafori** POSIX per regolare il flusso produttore-consumatore.
*   **Robustezza:** Utilizzo di wrapper personalizzati (`xerrori.h`) per una gestione degli errori centralizzata e diagnostica precisa (file e linea del crash).

### 4. Gestione Avanzata dei Segnali
Il sistema implementa un gestore dedicato per il segnale `SIGINT` (Ctrl+C):
*   Un thread specifico isola la gestione dei segnali tramite `sigwait`.
*   **Graceful Shutdown:** In caso di interruzione, il programma garantisce la chiusura delle pipe, la rimozione dei file temporanei e la deallocazione della memoria (verificato con **Valgrind**).

---

## Caratteristiche Tecniche Principali
*   **Linguaggi:** Java (JDK 11+), C (Standard C11).
*   **IPC:** Named Pipes (FIFO) per la comunicazione tra moduli.
*   **Memory Management:** Gestione manuale della memoria in C con focus sulla prevenzione dei memory leak.
*   **Strutture Dati:** Hash Map (Java), Code Dinamiche, ABR, Array ordinati.

---

## Struttura del Codice
*   `CreaGrafo.java`: Gestore del parsing e della logica del grafo.
*   `cammini.c`: Core engine per la BFS e la gestione dei thread.
*   `xerrori.h/c`: Libreria di supporto per la gestione robusta degli errori di sistema.

---
*Progetto sviluppato per dimostrare competenze in sistemi operativi, programmazione di sistema e algoritmi su grafi.*
