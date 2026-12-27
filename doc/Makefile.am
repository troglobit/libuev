dist_doc_DATA  = API.md
EXTRA_DIST     = Doxyfile.in alerts.awk libuev.css img mkrel.sh
DISTCLEANFILES = libuev.tag

if ENABLE_HTML
pkghtmldir     = $(docdir)/html

#
# Doxygen rules from m4/ax_prog_doxygen.m4
#
@DX_RULES@

all-local: doc

# Doxygen's search index lives in a subdirectory, so copy the tree
install-data-local:
	$(MKDIR_P) $(DESTDIR)$(pkghtmldir)
	cp -R html/. $(DESTDIR)$(pkghtmldir)/
	chmod -R u=rwX,go=rX $(DESTDIR)$(pkghtmldir)

uninstall-local:
	-rm -rf $(DESTDIR)$(pkghtmldir)

clean-local:
	-rm -rf html libuev.tag

# The README is the main page and refers to its logo by path in the repo
doc:  doxygen-doc
	$(MKDIR_P) html/doc/img
	$(INSTALL_DATA) $(srcdir)/img/logo-tagline.svg html/doc/img/
endif
