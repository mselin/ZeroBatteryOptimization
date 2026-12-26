# SPDX-License-Identifier: GPL-3.0-or-later
#
# The one place this repository's checks are defined. The agents' hooks in tools/hooks, CI and
# people all run these targets, so a check is written once. This file is not a build file: the
# app is built with CMake (see README.md), and CMake keeps its own Makefiles under build/.
#
#   make check-fast            seconds, no network, nothing compiled: what a session has to pass
#                              before it stops
#   make check-full            check-fast, then shellcheck, the desktop build with its tests, and
#                              every gate
#   make check-build           configure, build and test the desktop build, as the CI build job
#                              does (needs CMake 3.31 and the libraries listed in README.md)
#   make check-shell           shellcheck on the shell scripts
#   make lint-file FILE=path   the quick check for one file, run after each edit
#   make test                  the Python unit tests and, once there are any, the acceptance tests
#   make gates                 the gates whose analyzers are installed (part of check-fast)
#   make gates-all             every gate; one whose analyzer is missing fails
#   make gates-tools           install the analyzers, as CI does
#
# What is not here: the desktop simulator. A change to the root helper, the sudoers rule or the
# packaging is tried in the simulator by a person or an agent before release (AGENTS.md), and
# no target can stand in for looking at it.

# The guardrails' own scripts, and the maintainer scripts that run as root on the device.
# deploy.sh and tools/run-simulator.sh are not in this list yet: they have three shellcheck
# findings between them that are older than the list.
SHELL_SCRIPTS := tools/hooks/guard-paths.sh tools/hooks/lib.sh tools/hooks/lint-changed.sh \
	tools/hooks/stop-check.sh tools/gates/run tools/gates/introduced tools/gates/lib.sh \
	tools/blast-radius tools/hotspots tools/lint-file tools/oracle-guard-ci tools/path-guard-ci \
	tools/ticket .gates/analyze \
	packaging/postinst packaging/postrm packaging/prerm

.PHONY: check-build check-fast check-full check-shell check-sudoers gates-tools lint-file test

# The tests of the root helper, its stand-in for the simulator, and the packaging. They need
# nothing but Python's standard library. The C++ test is built first, so it runs in check-build.
test:
	python3 -m unittest discover -s tests
	if ls tests/acceptance/test_*.py >/dev/null 2>&1; then python3 -m unittest discover -s tests/acceptance; fi

# The gates come last: the Stop hook hands an agent the end of this output.
check-fast: test check-sudoers
	@tools/gates/run fast

# A sudoers file that does not parse can lock sudo for everyone on the device, so the rule is
# parsed wherever visudo is installed. CI always has it.
check-sudoers:
	@if command -v visudo >/dev/null 2>&1; then visudo -cf packaging/sudoers; \
	else echo "check-sudoers: visudo not found, packaging/sudoers not parsed"; fi

check-shell:
	shellcheck -x $(SHELL_SCRIPTS)

# The same three steps as the job "build (Ubuntu desktop)" in .github/workflows/ci.yml. The first
# configure fetches LVGL, so this is not part of check-fast. ctest runs the C++ test and the
# Python tests.
check-build:
	cmake --preset linux-x86-64
	cmake --build --preset linux-x86-64-dbg
	ctest --test-dir build/linux-x86-64 -C Debug --output-on-failure

check-full: check-fast check-shell check-build gates-all

# The analyzers behind the gates, at the versions they were tested with, every file checked
# against a hash in .github/requirements. Nothing installs them in a session: CI runs this, and
# so can a person (in a Python virtual environment, where the system's pip refuses to install).
# cppcheck and shellcheck come from the distribution: `apt-get install cppcheck shellcheck`.
# jscpd lands in node_modules beside its lock file, where .gates/gates.conf looks for it.
gates-tools:
	python3 -m pip install --require-hashes --only-binary :all: -r .github/requirements/requirements-gates.txt
	npm ci --ignore-scripts --prefix .github/requirements/jscpd

# FILE comes from the environment, where make puts it, and not through make's own expansion.
lint-file:
	@tools/lint-file "$$FILE"

# gates, gates-all and gates-report. Included last, so that `make` alone still runs the tests.
include tools/gates/gates.mk
