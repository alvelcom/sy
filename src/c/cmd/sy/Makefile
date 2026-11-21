SUBPKGS = core richtext vm unilex parser ast asteval builtin builtin/new builtin/str builtin/from+to builtin/jobs builtin/os builtin/runtime formatter
CROOT = ../..
PKG_NAME = main

include $(CROOT)/Makefile.pkg

.PHONY: build
build:
	@printf "%s\n" $(SUBPKGS) | xargs -P4 -I% -- $(MAKE) -s -C $(CROOT)/% pkg.o
	@printf "\tmake\tsy\n"
	@$(MAKE) -s sy

.PHONY: build_info.c
build_info.c:
	printf '#include "core/prelude.h"\nconst Str BuildDate = S("$(shell date -u "+%Y-%m-%d %H:%M:%S")");\nconst Str BuildVersion = S("0.0.0-bootstrap");' > $@

sy: $(OBJECTS) $(SUBARCHIVES) $(NSYNC_BUILD)/nsync.a
	@(cd $(CROOT) && echo $(SUBPKGS) | tr ' ' '\n' | sed 's,$$,/pkg.o,' | xargs ls -shCS | sed 's,/pkg.o,      ,g')
	@printf "\t$(CC)\t$@\n"
	$(CC) $(LFLAGS) $^ $(LIBS) -o $@ 
	@cp $@ $@.strip
	@strip $@.strip
	@gzip -fk $@.strip
	@ls -sh $@ $@.strip $@.strip.gz

.PHONY: run
run: build
	./sy
	

