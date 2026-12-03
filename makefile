all: sera kontrol

sera: sera.c ortak.h
	gcc -Wall -Wextra -g -pthread sera.c -o sera 

kontrol: kontrol.c ortak.h
	gcc -Wall -Wextra -g -pthread kontrol.c -o kontrol 

clean:
	rm -f sera kontrol