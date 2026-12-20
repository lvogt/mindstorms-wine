CC       ?= gcc
MINGW    ?= i686-w64-mingw32-gcc
CFLAGS   ?= -std=gnu17 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-stringop-truncation
# gnu17: GCC 15 defaults to C23, whose strtol/sscanf need glibc 2.38; gnu17 keeps nxtbridge at glibc >= 2.34
B        := build

all: $(B)/nxtbridge $(B)/libnxtfantom.so $(B)/fantom.dll $(B)/test_fantom

$(B):
	mkdir -p $(B)

$(B)/nxtbridge: src/nxtbridge.c src/mock_nxt.c src/mock_nxt.h src/bluez.c src/bluez.h src/nxt_proto.h | $(B)
	$(CC) $(CFLAGS) $(shell pkg-config --cflags libusb-1.0 dbus-1) -o $@ src/nxtbridge.c src/mock_nxt.c src/bluez.c \
	    $(shell pkg-config --libs libusb-1.0 dbus-1) -lpthread

$(B)/libnxtfantom.so: src/fantom.c src/bridge_client.c src/settings.c src/settings.h src/link.h src/nxt_proto.h | $(B)
	$(CC) $(CFLAGS) -fPIC -shared -fvisibility=hidden -o $@ src/fantom.c src/bridge_client.c src/settings.c -lpthread

# 32-bit Windows DLL for NXT-G under wine: plain cdecl exports, no MinGW runtime DLLs.
# _WIN32_WINNT: SRW locks and InitOnce need Vista; older mingw-w64 (Ubuntu 22.04) defaults to XP.
$(B)/fantom.dll: src/fantom.c src/bridge_client.c src/settings.c src/settings.h src/link.h src/nxt_proto.h | $(B)
	$(MINGW) $(CFLAGS) -D_WIN32_WINNT=0x0600 -shared -o $@ src/fantom.c src/bridge_client.c src/settings.c \
	    -Wl,--kill-at -static-libgcc -lws2_32

$(B)/test_fantom: test/test_fantom.c $(B)/libnxtfantom.so | $(B)
	$(CC) $(CFLAGS) -o $@ test/test_fantom.c -L$(B) -lnxtfantom -Wl,-rpath,'$$ORIGIN'

# runs the API test against a private mock bridge
check: all
	@port=$$((47000 + $$$$ % 900)); \
	$(B)/nxtbridge --mock --no-usb -p $$port & bp=$$!; sleep 0.3; \
	conf=$(B)/check.conf; printf '# written by make check\nport = %s\n' $$port > $$conf; \
	env -u NXTBRIDGE_PORT FANTOM_SHIM_CONF=$$conf $(B)/test_fantom; rc=$$?; kill $$bp; rm -f $$conf; exit $$rc

clean:
	rm -rf $(B)

.PHONY: all check clean
