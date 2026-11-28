IMAGE_NAME := traod-decomp

.PHONY: help docker-build docker-shell configure build progress clean

help:
	@echo "Targets:"
	@echo "  make docker-build              Build the Linux x86_64 PS2 decomp container"
	@echo "  make docker-shell              Open an interactive shell inside the container"
	@echo "  make configure ISO=/path.iso   Extract ELF, run splat, generate build.ninja"
	@echo "  make build                     Compile and link via ninja"
	@echo "  make progress                  Show .text decompilation progress"
	@echo "  make clean                     Remove build/ and generated build.ninja"

docker-build:
	docker build --platform linux/amd64 -t $(IMAGE_NAME) .

docker-shell:
	docker run --rm -it --platform linux/amd64 -v "$(CURDIR):/workspace" $(IMAGE_NAME)

PYTHON := $(if $(wildcard /.dockerenv),python3,$(if $(wildcard .venv/bin/python3),.venv/bin/python3,python3))

configure:
	$(PYTHON) configure.py $(if $(ISO),--iso "$(ISO)",)

build:
	ninja

progress:
	$(PYTHON) tools/progress.py

clean:
	rm -rf build build.ninja .ninja_log
