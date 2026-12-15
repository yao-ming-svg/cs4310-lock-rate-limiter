# Cal Poly Pomona CS 4310 final project -- hand-built locks for an API rate limiter.
#   make          build everything into build/
#   make test     correctness tests (one command, ~1 minute)
#   make reproduce  every measurement behind the report (about 15 minutes; see README)
#   make clean
CC      = gcc
CFLAGS  = -std=c11 -O2 -Wall -Wextra -pthread
BUILD   = build

all: $(BUILD)/stress $(BUILD)/bench $(BUILD)/pi_demo

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/stress: src/stress.c src/lock.c src/lock.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ src/stress.c src/lock.c

$(BUILD)/bench: src/bench.c src/lock.c src/lock.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ src/bench.c src/lock.c

$(BUILD)/pi_demo: src/pi_demo.c | $(BUILD)
	$(CC) $(CFLAGS) -o $@ src/pi_demo.c

test: all
	tests/run_tests.sh

reproduce: all
	bench/run_all.sh

plots:   # redraw figures and tables from the CSVs already in results/ (seconds, no re-measuring)
	python3 bench/plot_scale.py
	python3 bench/plot_latency.py
	python3 bench/plot_sweep.py
	python3 bench/make_tables.py

clean:
	rm -rf $(BUILD)

.PHONY: all test reproduce plots clean
