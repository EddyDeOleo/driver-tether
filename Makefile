# DriverTether root Makefile.
# The authoritative build driver on the Windows dev host (which has no
# `make`) is scripts/make-all.bat; these targets delegate to it so that
# `make all|deploy|test|clean` works wherever make exists.
all:
	scripts\make-all.bat all

deploy:
	scripts\make-all.bat deploy

test:
	scripts\make-all.bat test

clean:
	scripts\make-all.bat clean
