####### Tools and options

CC            = gcc
DEFINES       =
CFLAGS        = -pipe -O2 -Wall -Wextra -fPIC $(DEFINES)
LINK          = g++
LFLAGS        = -Wl,-O1

####### Application and dirs

MAKEFILE    = $(lastword $(MAKEFILE_LIST))
SOURCEDIR 	= $(dir $(realpath $(MAKEFILE)))
SOURCES     = $(wildcard *.c)
OBJECTS		= $(patsubst %.c,%.o,$(SOURCES))
APP			= led
APPTEST 	= $(APP)_utest
ARCNAME		= $(APP)-linux-amd64.tgz
LIBS        = -lpcre2-8 -lb64
VERSION     = 1.1.1
INSTALLDIR  = /usr/local/bin/
MANDIR      = /usr/local/share/man/man1/
MANPAGE     = $(APP).1
LOWDOWN     = lowdown

####### Build rules

all: $(APP) $(APPTEST) $(HOME)/.local/bin/$(APP) VERSION

%.o : %.c $(APP).h
	$(CC) -c $(CFLAGS) -I$(SOURCEDIR) $< -o $@

$(APP): $(filter-out $(APPTEST).o, $(OBJECTS))
	$(LINK) $(LFLAGS) -o $@ $^ $(LIBS)

$(APPTEST): $(filter-out $(APP).o, $(OBJECTS))
	$(LINK) $(LFLAGS) -o $@ $^ $(LIBS)

VERSION: $(MAKEFILE)
	echo $(VERSION) > $@

$(HOME)/.local/bin/$(APP):
	mkdir -p $(HOME)/.local/bin
	ln -s -f $(SOURCEDIR)$(APP) $@

clean:
	rm -f *.o $(APP) $(APP)test $(APPTEST)
	rm -f ~/.local/bin/$(APP)
	rm -f *.tgz
	rm -f $(MANPAGE)
	rm -rf test

distclean: clean

####### Test

utest: $(APPTEST)
	./led_utest

test: $(APP) utest
	./test.sh

####### Documentation

man: $(MANPAGE)

$(MANPAGE): README.md
	@command -v $(LOWDOWN) >/dev/null 2>&1 || { echo "ERROR: $(LOWDOWN) not found"; exit 1; }
	$(LOWDOWN) -s -t man -M title=$(APP) -M section=1 -o $@ README.md

####### Install and package

$(ARCNAME): all
	rm -f $(ARCNAME)
	tar -czf $(ARCNAME) $(APP)

install: $(APP) $(MANPAGE)
	sudo mkdir -p $(INSTALLDIR) $(MANDIR)
	sudo cp $(SOURCEDIR)$(APP) $(INSTALLDIR)$(APP)
	sudo cp $(SOURCEDIR)$(MANPAGE) $(MANDIR)$(MANPAGE)

uninstall:
	sudo rm -f $(INSTALLDIR)$(APP)
	sudo rm -f $(MANDIR)$(MANPAGE)

deb: $(APP)
	#not implemented

####### Install and package

release: $(ARCNAME)
	git pull
	@if ! ./$(APP) '^## Release $(VERSION)$$' -f CHANGELOG.md >/dev/null; then \
		./$(APP) -p 's/\A# CHANGELOG\n+/# CHANGELOG\n\n## Release $(VERSION)\n\n/e' -F -f CHANGELOG.md >/dev/null; \
	fi
	git add * || true
	git commit -a -m "prepare release $(VERSION)" || true
	git tag -a -f $(VERSION) -m "release $(VERSION)"
	git push --delete origin $(VERSION) || true
	git push --all
	git push --tags

publish: clean release
	@command -v gh >/dev/null 2>&1 || { echo "ERROR: gh not found"; exit 1; }
	@set -e; \
	notes=$$(mktemp); \
	trap 'rm -f "$$notes"' EXIT; \
	./$(APP) '^## Release $(VERSION)$$' +1 '^## Release ' -f CHANGELOG.md > "$$notes" || true; \
	test -s "$$notes" || { echo "ERROR: no CHANGELOG.md block for version $(VERSION)"; exit 1; }; \
	gh release create "$(VERSION)" "$(ARCNAME)" --title "$(VERSION)" --notes-file "$$notes" --verify-tag
