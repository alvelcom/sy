CROOT = ..

include ../Makefile.pkg

unicode.c: unicode_tables.inc

unicode_tables.inc:
	(cd unicode && go run gen_unicode_tables.go) > unicode_tables.inc

