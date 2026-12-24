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
.PHONY: test-controller-actions
.PHONY: test-log-traversal
test-log-traversal: check-uv ## Run explicit LOG count/record exact result checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_log_traversal.py

test-controller-actions: check-uv ## Run explicit selected power/peripheral flag action checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_controller_actions.py

test-timers: check-uv ## Run canonical timer/program/current-caller native checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_timer_commands.py

.PHONY: test-version-readouts
test-version-readouts: check-uv ## Run optional VERSION/identity composition native checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_version_readouts.py

.PHONY: test-pdo-request
test-pdo-request: check-uv ## Run checked PDO request admission/poll-caller checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_pdo_request.py

.PHONY: test-high-pdo-raw
test-high-pdo-raw: check-uv ## Run entity-free high-ID passive raw receive checks.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_high_pdo_raw.py

.PHONY: test-reported-node
test-reported-node: check-uv ## Run maintained NODE ACTUAL entity-free backend coverage.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_reported_node.py

.PHONY: test-grouped-read
test-grouped-read: check-uv ## Run real two-member grouped TEXT raw retrieval coverage.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_grouped_read.py

.PHONY: test-error-bitmap
test-error-bitmap: check-uv ## Run shared typed ERROR bitmap backend coverage.
	uv run --with esphome==$(ESPHOME_VERSION) python -B tests/test_error_bitmap.py
