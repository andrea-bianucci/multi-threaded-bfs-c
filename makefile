
# PER IL C
CC=gcc
CFLAGS=-std=c11 -Wall -g -O3 -pthread
LDLIBS=-lm -lrt -pthread

EXECS=cammini.out

# Default target
all: $(EXECS) classes

# Regola per creare l'eseguibile C
%.out: %.o xerrori.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# Regola per compilare .c che include xerrori.h
%.o: %.c xerrori.h
	$(CC) $(CFLAGS) -c $< -o $@

# PER IL JAVA
JFLAGS = -g
JC = javac
.SUFFIXES: .java .class
.java.class:
	$(JC) $(JFLAGS) $*.java

CLASSES = \
        CreaGrafo.java \
        Attore.java

classes: $(CLASSES:.java=.class)

# CLEAN
clean:
	rm -f *.class nomi.txt grafo.txt
	rm -f *.o *.out
