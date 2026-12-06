INC := -I./include/VASPMATE_include/
INC += -I./include/Error_Recovery_include/
CURRENT_DIR=$(shell pwd)
UNAME_S := $(shell uname -s)
DEPS_DIR := $(CURRENT_DIR)/deps
LIB_DIR := $(DEPS_DIR)/lib
INCLUDE_DIR := $(DEPS_DIR)/include

FFTW_SOURCE = fftw-$(FFTW_VERSION).tar.gz
OPENSSL_SOURCE = openssl-$(OPENSSL_VER).tar.gz
ZLIB_SOURCE = zlib-$(ZLIB_VER).tar.gz
LIBSSH2_SOURCE = libssh2-$(LIBSSH2_VER).tar.gz
POCO_SOURCE = poco-$(POCO_VER).tar.gz
LIBMSYM_SOURCE = libmsym.tar.gz
SPGLIB_SOURCE = spglib.tar.gz
SQLITE3_SOURCE = sqlite3.tar.gz
YAML_SOURCE = yaml.tar.gz

ifeq ($(UNAME_S),Linux)
    LDFLAGS = -static -ldl -Wl,--whole-archive -lpthread -Wl,--no-whole-archive
    STATIC_FLAG = -fPIC
    POCO_CONFIG = Linux
else ifeq ($(findstring CYGWIN,$(UNAME_S)),CYGWIN)
    LDFLAGS = -static -Wl,--enable-runtime-pseudo-reloc
    STATIC_FLAG = -static
    POCO_CONFIG = Cygwin
else ifeq ($(findstring MINGW,$(UNAME_S)),MINGW)
    LDFLAGS = -static -lws2_32
    STATIC_FLAG = -static
    POCO_CONFIG = MinGW
else ifeq ($(UNAME_S),Darwin)
    LDFLAGS = -framework Security -framework CoreFoundation
    STATIC_FLAG = -fPIC
    POCO_CONFIG = Darwin
endif

ifeq ($(findstring CYGWIN,$(UNAME_S)),CYGWIN)
    OPENSSL_CONFIGURE_FLAGS = -lws2_32 -lcrypt32
    LIBSSH2_CONFIGURE_LIBS = -lcrypt32 -lws2_32
    LIBSSH2_EXTRA_LDFLAGS = -L/usr/lib/w32api
    LIBSSH2_DISABLE_EXAMPLES = --disable-examples-build
else ifeq ($(findstring MINGW,$(UNAME_S)),MINGW)
    OPENSSL_CONFIGURE_FLAGS = -lws2_32 -lcrypt32
    LIBSSH2_CONFIGURE_LIBS = -lcrypt32 -lws2_32
    LIBSSH2_EXTRA_LDFLAGS = -L/mingw64/lib
    LIBSSH2_DISABLE_EXAMPLES = --disable-examples-build
else
    OPENSSL_CONFIGURE_FLAGS = 
    LIBSSH2_CONFIGURE_LIBS = 
    LIBSSH2_EXTRA_LDFLAGS = 
    LIBSSH2_DISABLE_EXAMPLES = 
endif

LFLAGS := -L$(DEPS_DIR)/lib -lspg -lyaml-cpp -lfftw3 -lmsym -lstdc++ -lsqlite3 -lpthread -ldl \
          -lssh2 -lssl -lcrypto -lz -lPocoUtil -lPocoXML -lPocoJSON -lPocoFoundation

ifeq ($(UNAME_S),Linux)
    LFLAGS += -lrt
else ifeq ($(findstring CYGWIN,$(UNAME_S)),CYGWIN)
    LFLAGS += -lcrypt32
else ifeq ($(findstring MINGW,$(UNAME_S)),MINGW)
    LFLAGS += -lcrypt32
endif

OPENSSL_VER := 3.4.2
ZLIB_VER := 1.3.1
LIBSSH2_VER := 1.11.1
FFTW_VERSION := 3.3.10
POCO_VER := 1.11.8fix

OPENSSL_DIR = openssl-$(OPENSSL_VER)
ZLIB_DIR = zlib-$(ZLIB_VER)
LIBSSH2_DIR = libssh2-$(LIBSSH2_VER)
FFTW_DIR = fftw-$(FFTW_VERSION)
POCO_DIR = poco-$(POCO_VER)
LIBMSYM_DIR = libmsym
SPGLIB_DIR = spglib
SQLITE3_DIR = sqlite3
YAML_DIR = yaml

CC := g++

FLAGS := -O2 -std=c++11 $(LDFLAGS) \
        -I./ -I$(DEPS_DIR)/include \
        -L$(DEPS_DIR)/lib \
        -L$(DEPS_DIR)/bin

SOURCE := $(wildcard ./src/*.cpp) \
	  $(wildcard ./src/VASPMATE_src/*.cpp) \
	  $(wildcard ./src/Stochastics_src/*.cpp) \
	  $(wildcard ./include/Energy_Minimization/*.cpp) \
	  $(wildcard ./include/Energy_Minimization/QB/*.cpp) \
	  $(wildcard ./include/Energy_Minimization/QSPG/*.cpp) \
	  $(wildcard ./src/Task_Polling_src/*.cpp) \
	  $(wildcard ./src/Error_Recovery_src/*.cpp) \
	  $(wildcard ./src/Evolutionary_src/*.cpp) \
	  $(wildcard ./src/help_src/*.cpp) \
	  $(wildcard ./src/MEP_src/*.cpp) \
	  $(wildcard ./src/ssh_src/*.cpp) \
	  $(wildcard ./src/poco_src/*.cpp)


OBJS := $(patsubst %.cpp, %.o, $(SOURCE))

.PHONY: all
all: VASPMATE

$(OBJS): | deps

clean_sources:
	@echo "Cleaning up dependency source directories..."
	rm -rf $(OPENSSL_DIR) $(ZLIB_DIR) $(LIBSSH2_DIR) $(FFTW_DIR) $(POCO_DIR) $(LIBMSYM_DIR) $(SPGLIB_DIR) $(SQLITE3_DIR) $(YAML_DIR)

deps: $(DEPS_DIR) libssl zlib libssh2 fftw poco spg msym sqlite yaml clean_sources

actual_deps: clean_dirs libssl zlib libssh2 fftw poco spg msym sqlite yaml clean_sources

$(DEPS_DIR):
	@mkdir -p $(DEPS_DIR)/lib $(DEPS_DIR)/include

clean_dirs:
	@if [ -d "$(OPENSSL_DIR)" ]; then rm -rf $(OPENSSL_DIR); fi
	@if [ -d "$(ZLIB_DIR)" ]; then rm -rf $(ZLIB_DIR); fi
	@if [ -d "$(LIBSSH2_DIR)" ]; then rm -rf $(LIBSSH2_DIR); fi
	@if [ -d "$(FFTW_DIR)" ]; then rm -rf $(FFTW_DIR); fi
	@if [ -d "$(POCO_DIR)" ]; then rm -rf $(POCO_DIR); fi
	@if [ -d "$(LIBMSYM_SOURCE)" ]; then rm -rf $(LIBMSYM_SOURCE); fi
	@if [ -d "$(SPGLIB_SOURCE)" ]; then rm -rf $(SPGLIB_SOURCE); fi
	@if [ -d "$(SQLITE3_SOURCE)" ]; then rm -rf $(SQLITE3_SOURCE); fi
	@if [ -d "$(YAML_SOURCE)" ]; then rm -rf $(YAML_SOURCE); fi

libssl: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libssl.a" ]; then \
		echo "Building OpenSSL..."; \
		tar -zxvf $(OPENSSL_SOURCE); \
		cd $(OPENSSL_DIR) && \
		./config $(STATIC_FLAG) --prefix=$(DEPS_DIR) --libdir=lib no-shared no-dso $(OPENSSL_CONFIGURE_FLAGS) && \
		$(MAKE) && $(MAKE) install_sw; \
	else \
		echo "OpenSSL already built"; \
	fi

zlib: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libz.a" ]; then \
		echo "Building zlib..."; \
		tar -zxvf $(ZLIB_SOURCE); \
		cd $(ZLIB_DIR) && \
		./configure --static --prefix=$(DEPS_DIR) && \
		$(MAKE) && $(MAKE) install; \
	else \
		echo "zlib already built"; \
	fi

libssh2: | libssl zlib $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libssh2.a" ]; then \
		echo "Building libssh2..."; \
		tar -zxvf $(LIBSSH2_SOURCE); \
		cd $(LIBSSH2_DIR) && \
		export PKG_CONFIG_PATH="$(DEPS_DIR)/lib/pkgconfig" && \
		export OPENSSL_LIBS="-lssl -lcrypto" && \
		win_path=$(echo "$(DEPS_DIR)" | sed 's/\/\([a-zA-Z]\)\//\1:\//'); \
		./configure --prefix=$(DEPS_DIR) --enable-static \
			--disable-shared --with-crypto=openssl \
			--with-libssl-prefix=$(DEPS_DIR) \
			--with-libz-prefix=$(DEPS_DIR) \
			$(LIBSSH2_DISABLE_EXAMPLES) \
			CPPFLAGS="-I$(DEPS_DIR)/include" \
			LDFLAGS="-L$(DEPS_DIR)/lib $(LIBSSH2_EXTRA_LDFLAGS)" \
			LIBS="$(LIBSSH2_CONFIGURE_LIBS)" \
			$(if $(filter CYGWIN MINGW,$(UNAME_S)),--prefix="$$win_path",) \
			CFLAGS="$(if $(filter Linux Darwin,$(UNAME_S)),-pthread,)"; \
		$(MAKE) && $(MAKE) install; \
	else \
		echo "libssh2 already built"; \
	fi

fftw: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libfftw3.a" ]; then \
		echo "Building FFTW..."; \
		tar -zxvf $(FFTW_SOURCE); \
		cd $(FFTW_DIR) && \
		chmod +x configure install-sh && \
		./configure --prefix=$(DEPS_DIR) --disable-dependency-tracking && \
		make && make install; \
	else \
		echo "FFTW already built"; \
	fi

poco: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libPocoFoundation.a" ]; then \
		echo "Building POCO for $(POCO_CONFIG)..."; \
		tar -zxvf $(POCO_SOURCE); \
		cd $(POCO_DIR) && \
		./configure --config=$(POCO_CONFIG) --prefix=$(DEPS_DIR) \
			--no-tests --no-samples --static \
			--omit=Data,PageCompiler,PDF,MongoDB,Redis; \
		$(MAKE) && $(MAKE) install; \
		if [ "$(findstring CYGWIN,$(UNAME_S))" != "" ]; then \
			echo "Adjusting POCO libraries for Cygwin..."; \
			mv -v $(DEPS_DIR)/bin/cygPoco*.a $(DEPS_DIR)/lib/; \
			cd $(DEPS_DIR)/lib && \
			for lib in cygPoco*.a; do \
				newname="lib$${lib#cyg}"; \
				echo "Renaming $$lib to $$newname"; \
				mv -v "$$lib" "$$newname"; \
			done; \
		fi; \
	else \
        echo "POCO already built"; \
	fi
	
msym: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libmsym.a" ]; then \
		echo "Building libmsym..."; \
		tar -zxvf $(LIBMSYM_SOURCE); \
		$(MAKE) -C libmsym DEPS_DIR=$(DEPS_DIR) install; \
	else \
		echo "libmsym already built"; \
	fi
	
spg: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libspg.a" ]; then \
		echo "Compiling spglib to deps"; \
		tar -zxvf $(SPGLIB_SOURCE); \
		$(MAKE) -C spglib DEPS_DIR=$(DEPS_DIR) install; \
	else \
		echo "spglib already built in deps"; \
	fi

sqlite: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libsqlite3.a" ]; then \
		echo "Building sqlite3..."; \
		tar -zxvf $(SQLITE3_SOURCE); \
		$(MAKE) -C sqlite3 DEPS_DIR=$(DEPS_DIR) install; \
	else \
		echo "sqlite3 already built"; \
	fi

yaml: | $(DEPS_DIR)
	@if [ ! -f "$(DEPS_DIR)/lib/libyaml-cpp.a" ]; then \
		echo "Building yaml-cpp..."; \
		tar -zxvf $(YAML_SOURCE); \
		$(MAKE) -C yaml DEPS_DIR=$(DEPS_DIR) install; \
	else \
		echo "yaml-cpp already built"; \
	fi

VASPMATE: deps $(OBJS)
	$(CC) -o $@ $(OBJS) $(FLAGS) $(LFLAGS)
	mv VASPMATE ./bin/
	@echo ""
	@echo "==============================================================="
	@echo "=====               COMPILE SUCCESSFUL!                   ====="
	@echo "=====     VASPMATE executable built in ./bin/ directory   ====="
	@echo "==============================================================="
	@echo ""
	@rm -rf $(OPENSSL_DIR) $(ZLIB_DIR) $(LIBSSH2_DIR) $(FFTW_DIR) $(POCO_DIR) $(LIBMSYM_DIR) $(SPGLIB_DIR) $(SQLITE3_DIR) $(YAML_DIR)

%.o: %.cpp
	$(CC) -o $@ -c $< \
		$(INC) $(FLAGS)

clean:
	@rm -rf $(OBJS)
	@echo "Object files cleaned"

cleanall: clean clean_dirs
	@rm -rf $(DEPS_DIR)
	@echo "All build artifacts and dependencies cleaned"
