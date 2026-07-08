.PHONY: clean format format-check

SRC_FILES := $(shell find ./lib -name '*.cpp' -print)
HDR_FILES := $(shell find ./include -name '*.hpp' -print)

format:
	clang-format -i -style=file $(SRC_FILES) $(HDR_FILES)

# Check that the code base is formatted
format-check:
	clang-format --dry-run --Werror -style=file $(SRC_FILES) $(HDR_FILES) || { echo "Run `make format` to fix formatting issues"; exit 1; }

clean:
	rm -rf build src-gen

