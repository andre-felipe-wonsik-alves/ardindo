SERIAL_DIR := src/backend/serial

.PHONY: run run-api install

run:
	cd $(SERIAL_DIR) && .venv/bin/python main.py

run-api:
	src/backend/serial/.venv/bin/python src/backend/api/api.py

install:
	python3 -m venv $(SERIAL_DIR)/.venv
	$(SERIAL_DIR)/.venv/bin/pip install -r $(SERIAL_DIR)/requirements.txt
