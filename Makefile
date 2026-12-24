# Project-specific configuration
PROJECT := zehnder-comfoair-q
# Default board
BOARD := m5stack-atoms3

include Makefile.common

.PHONY: test
test: check-uv ## Run host C++ startup/feedback regression tests (no device needed).
	uv run --with esphome==$(ESPHOME_VERSION) python tests/test_startup.py

.PHONY: test-commands
test-commands: check-uv ## Run normal canonical command/configuration/native checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_commands.py

.PHONY: test-timers
test-timers: check-uv ## Run canonical timer/program/current-caller native checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_timer_commands.py
