import java.io.*;
import java.util.*;

public class CreaGrafo {

    public static void main(String[] args) {
        if (args.length != 2) {
            System.err.println("Uso: java CreaGrafo name.basics.tsv title.principals.tsv");
            System.exit(1);
        }

        String fileAttori = args[0];
        String fileTitoli = args[1];

        Map<Integer, Attore> attori = new HashMap<>();
        Map<String, Set<Integer>> castPerTitolo = new HashMap<>(); // tiene traccia di tutti gli attori coinvolti per ciascun film

        // lettura file nome.basic.tsv
        try { 
            BufferedReader br = new BufferedReader(new FileReader(fileAttori)); // leggono e scrivono a blocchi, per tanto fondamentali per file grandi
            String linea = br.readLine(); // salto la prima riga che rappresenta i campi della "tabella" (intestazione)
            while ((linea = br.readLine()) != null) { // inizio il ciclo di lettura
                String[] campi = linea.split("\t");

                if (campi.length < 6) continue; // salto le righe che sono mal formattate

                String nconst = campi[0];
                String nome = campi[1];
                String annoNascita = campi[2];
                String professione = campi[4].trim(); // mi assicuro che non contenga spazi all'inzio e alla fine

                if (annoNascita.equals("\\N")) continue; // salto le righe che hanno l'anno di nascita indefinito
                
                String[] professioni = professione.split(","); // splitto la stringa professione in corrispondenza della ","
                boolean isActor = false;
                for (String p : professioni) {
                    if (p.equals("actor") || p.equals("actress")) {
                        isActor = true; // se si tratta di un attore o di un'attrice
                        break; // interrompo il ciclo
                    }
                }
                if (!isActor) continue; // salto le righe che hanno la professione diverso da attore


                int codice = Integer.parseInt(nconst.substring(2));  // sto prendendo la sottostringa di nconst a partire dall'indice 2 (incluso) fino alla fine
                int anno = Integer.parseInt(annoNascita);

                attori.put(codice, new Attore(codice, nome, anno));
            }
            br.close();
        }catch (Exception e){
            System.err.println("Errore: " + e);
            e.printStackTrace();
            System.exit(2);
        }

        // ordino gli attori in ordine crescente per codice
        List<Integer> attori_ordinati = new ArrayList<>(attori.keySet()); // creo un lista ordinata per le chiavi dell'HashMap attori => i codici (vedi riga 39)
        Collections.sort(attori_ordinati);

        // scrivo in nomi.txt: il codice, il nome e l'anno di nascita di ogni attore in formato tsv
        try {  
            
            PrintWriter pw = new PrintWriter(new BufferedWriter(new FileWriter("nomi.txt"))); // scrive un intera riga sul file

            for (int codice : attori_ordinati) {
                Attore a = attori.get(codice);
                pw.println(codice + "\t" + a.getNome() + "\t" + a.getAnno());
            }
            
            pw.close();
        }catch (Exception e){
            System.err.println("Errore: " + e);
            e.printStackTrace();
            System.exit(3);
        }

        // lettura file nome.basic.tsv
        try {
            BufferedReader br = new BufferedReader(new FileReader(fileTitoli));
            String linea = br.readLine(); // salto la prima riga che rappresenta i campi della "tabella" (intestazione)
            while ((linea = br.readLine()) != null) { // fino alla fine del file

                String[] campi = linea.split("\t"); // splitto le righe in corrispodnenza delle tabulazioni \t

                if (campi.length < 3) continue; // salto le righe che sono mal formattate (per sicurezza)

                String tconst = campi[0];
                String nconst = campi[2];

                if (!nconst.startsWith("nm")) continue; // per completezza

                int codice;
                try {
                    codice = Integer.parseInt(nconst.substring(2));  // sto prendendo la sottostringa di nconst a partire dall'indice 2 (incluso) fino alla fine
                } catch (NumberFormatException e) {
                    continue; // se eccezione salto questo attore
                }

                if (!attori.containsKey(codice)) continue;  // verifico se effettivamente queste persone sono attori, altrimenti le scarto

                // controllo se il titolo è gia nell'HashMap
                // -    Se si allora aggiungo il codice di questo altro autore che ha contribuito
                // -    Se no allora creo un'associazione e lo aggiungo
                if (!castPerTitolo.containsKey(tconst)) {
                    castPerTitolo.put(tconst, new HashSet<>());
                }
                castPerTitolo.get(tconst).add(codice);


            }
            br.close();
        }catch (Exception e){
            System.err.println("Errore: " + e);
            e.printStackTrace();
            System.exit(4);
        }

       // adesso inizio a popolare l'attributo coprotagonisti per ogni attore
       // evito troppe dichiarazioni
       int a1;
       int a2;
       for (Set<Integer> cast : castPerTitolo.values()) {
            /*
                castPerTitolo è una Map<String, Set<Integer>>, quindi Il metodo .values() 
                restituisce una Collection di tutti i Set<Integer> che sono i valori della mappa, ovvero
                una Collection<Set<Integer>>, cioè una collezione di insiemi di codici attori che hanno lavorato a ciascun titolo.
            */
            List<Integer> lista = new ArrayList<>(cast);
            int n = lista.size();
            for (int i = 0; i < n; i++) {
                for (int j = i + 1; j < n; j++) {
                    a1 = lista.get(i); // attore 1
                    a2 = lista.get(j); // attore 2
                    attori.get(a1).coprotagonisti.add(a2);
                    attori.get(a2).coprotagonisti.add(a1);
                }
            }
        }

        // scriviamo grafo.txt, dove per ogni attore deve essere indicato il suo codice, 
        // il numero dei suoi coprotagonisti e l'elenco ordinato dei codici dei suoi coprotagonisti
        try {
            PrintWriter pw = new PrintWriter(new BufferedWriter(new FileWriter("grafo.txt")));

            Attore a = null; // per evitare troppe dichiarazioni

            for (int i : attori_ordinati){

                a = attori.get(i);

                Set<Integer> co = a.coprotagonisti;
                List<Integer> co_ordinati = new ArrayList<>(co);
                if (co_ordinati.isEmpty()) continue; // salta attori senza coprotagonisti

                Collections.sort(co_ordinati); // ordino i coprotagonisti

                pw.print(a.getCodice() + "\t" + co_ordinati.size());
                for (int c : co_ordinati) {
                    pw.print("\t" + c);
                }
                pw.println();
            }
            
            pw.close();
        }catch (Exception e){
            System.err.println("Errore: " + e);
            e.printStackTrace();
            System.exit(5);
        }
    }
}
