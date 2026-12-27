ACLOCAL_AMFLAGS     = -I m4
SUBDIRS             = src test
DIST_SUBDIRS        = doc src examples test
doc_DATA            = README.md LICENSE
EXTRA_DIST          = README.md LICENSE AUTHORS ChangeLog.md
EXTRA_DIST         += bench/compare.sh bench/plot.gp

if ENABLE_EXAMPLES
SUBDIRS            += examples
endif

if ENABLE_DOXYGEN
SUBDIRS            += doc
.PHONY: doc
doc:
	$(MAKE) -C @top_builddir@/doc $@

dist-hook: doc
else
doc:
	@echo "Doxygen documentation disabled, skipping ..."
endif

package:
	@debuild -uc -us -B --lintian-opts --profile debian -i -I --show-overrides
