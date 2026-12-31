CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c17
CPPFLAGS += $(shell pkg-config --cflags json-c libcurl openssl libarchive)
LDLIBS += $(shell pkg-config --libs json-c libcurl openssl libarchive)
flake: main.o repository.o native.o store.o resolve.o upgrade.o
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)
main.o: config.h repository.h upgrade.h
upgrade.o: upgrade.h repository.h
repository.o: repository.h
.PHONY: clean
clean:
	rm -f flake main.o repository.o native.o store.o resolve.o upgrade.o
