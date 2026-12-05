DIRS = web web/word web/topic web/tutorial
TARGETS = $(shell ls {word,topic,tutorial}/*.rst \
		  | sed -E 's,^(.*).rst,web/\1.html,')
ROOT =					\
	web/singlepage.html \
	web/singlepage.md   \
	web/index.html 		\
	web/formatters.html

.PHONY: build
build: $(DIRS) $(TARGETS) $(ROOT)

site.tar.gz: build
	tar czf $@ -C web/ .

.PHONY: clean
clean:
	rm -rf web

$(DIRS):
	mkdir -p $@

PANDOC = pandoc 													\
	 --standalone 													\
	 --template template.html										\
	 $(PANDOC_OPTS)

PANDOC_OPTS = \
	--lua-filter filter.lua											\
	-M lang=en														\
	-M source="$<"													\
	-M location="$(shell echo "$@" | sed -E 's,web,,')" 			\
	-M date-meta="$(shell stat -c "%y" $< | awk '{print $$1}')"

web/index.html: index.rst template.html web web/style.css
	$(PANDOC) -o $@  $<

web/singlepage.html: singlepage.rst template.html style.css web/font.css
	$(PANDOC) 							\
		-M single-page=true				\
		--toc=true						\
		-o $@ $<

web/singlepage.md: singlepage.rst template.html style.css web/font.css
	pandoc $(PANDOC_OPTS)				\
		-M single-page=true				\
		--toc=true						\
		-o $@ $<

web/%.html: %.rst template.html menu.html web web/style.css web/font.css
	$(PANDOC) 							\
		-M include-menu=true            \
		-o $@ $<

menu.html: menu.rst sitemap.json
	pandoc --lua-filter filter.lua -o $@ $<
	sed -i 's/[$$]/\&dollar;/' $@

web/dev-builds/index.json:
	[ -f "$@" ] || touch "$@"

dev-builds-list.html: web/dev-builds/index.json
	./gen-devlist.sy

web/dev-builds/index.html: dev-builds.rst dev-builds-list.html web/dev-builds/list.html
	$(PANDOC)							\
		-M include-menu=true			\
		-o $@ dev-builds.rst

web/index.html: bits/examples.rst

sitemap.json:
	sy ./gen-graph.sy

web/style.css: style.css
	cp $< $@

web/font.css:
	sy ./get-fonts.sy

sysh.1: intro.rst
	pandoc                              \
		--metadata title="syshell"      \
		--standalone                    \
        --to man                        \
		-o sysh.1                       \
		intro.rst
