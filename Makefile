SHELL := /bin/bash
IDF_PATH ?= $(HOME)/esp/esp-idf
BOARD ?= d1l
# Slow enough for long cables and USB hubs
BAUD ?= 230400
PORT ?= $(firstword $(wildcard /dev/cu.usbserial-* /dev/ttyUSB*))
SEEED := firmware/third_party/SenseCAP_Indicator_ESP32
SEEED_COMMIT := 77edb8d2b9a92fc67965c1b2d4a838f0d09a1800
CJSON := $(IDF_PATH)/components/json/cJSON
BUILD := build/$(BOARD)
IDF = export IDF_PATH=$(IDF_PATH); source $(IDF_PATH)/export.sh >/dev/null && cd firmware && \
	idf.py -B $(BUILD) -DSDKCONFIG=$(BUILD)/sdkconfig -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/$(BOARD).defaults"

.PHONY: run setup build flash monitor erase test preview
run:            ## laptop program: reads the plans and answers the screen
	@python3 laptop/usage.py
setup:          ## fetch Seeed's board support at a fixed version
	@test -d $(SEEED) || git clone -q https://github.com/Seeed-Solution/SenseCAP_Indicator_ESP32.git $(SEEED)
	@git -C $(SEEED) checkout -q $(SEEED_COMMIT)
	@test -f firmware/config.h || cp firmware/config.example.h firmware/config.h
build:
	@$(IDF) build
flash:          ## build and install on the screen
	@test -n "$(PORT)" || { echo "No screen found. Plug it in or pass PORT=..."; exit 1; }
	@if grep -Eq '^#define STANDALONE +1' firmware/config.h; then \
	  echo "WARNING: standalone mode. Your WiFi password, keys and logins will be stored on the"; \
	  echo "device UNENCRYPTED. Anyone who holds it can copy them. See README.md, Standalone mode."; \
	  read -r -p "Type yes to continue: " answer; [ "$$answer" = yes ] || exit 1; fi
	@$(IDF) -p $(PORT) -b $(BAUD) flash
monitor:
	@$(IDF) -p $(PORT) monitor
erase:          ## wipe the screen, including WiFi password and logins
	@$(IDF) -p $(PORT) erase-flash
test:           ## check both plan readers and the USB messages
	@mkdir -p build && cc -Wall -Werror -Ifirmware/main -I$(CJSON) tests/test_usage.c firmware/main/usage.c $(CJSON)/cJSON.c -lm -o build/test_usage && build/test_usage
	@python3 tests/test_laptop.py "$(CJSON)"
preview:        ## draw the real screen code on this computer
	@tests/preview.sh
