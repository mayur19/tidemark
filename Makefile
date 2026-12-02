BUILD ?= build
PROFILE ?= dev

.PHONY: all build test web bars compress trend bench serve digest clean

all: build

build:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Release >/dev/null
	cmake --build $(BUILD) -j4

test: build
	$(BUILD)/tm_tests

web:
	cd web && npx tsc -p .

# Every bar, in the order they are reported in the README.
bars: build
	-$(BUILD)/tmcompress --profile $(PROFILE)
	-$(BUILD)/tmtrend --profile $(PROFILE) --store data/$(PROFILE)
	-$(BUILD)/tmbench --profile $(PROFILE)

compress: build
	$(BUILD)/tmcompress --profile $(PROFILE)

trend: build
	$(BUILD)/tmtrend --profile $(PROFILE) --store data/$(PROFILE)

bench: build
	$(BUILD)/tmbench --profile $(PROFILE)

digest: build
	$(BUILD)/tmgen --profile dev --digest

serve: build web
	$(BUILD)/tidemarkd --profile $(PROFILE) --web web --port 8470

clean:
	rm -rf $(BUILD) web/dist
